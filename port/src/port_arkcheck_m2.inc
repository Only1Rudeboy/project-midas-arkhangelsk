/* ------------------------------------------------------------------ GM-27 batch M2 GE_ARK_ARKAI_M2: perception, stealth & surroundings
 * Included by port_arkcheck.c (uses its harness helpers). 007, Dam start; the harness only puts Bond / a soldier somewhere,
 * presses buttons or fires one of the stock engine hooks (glass / camera / explosion / smoke) - every reaction is the AI's own.
 *   elev     per zone: a soldier with Bond clearly above him and clearly below him (towers, stairs, galleries) - he must see
 *            and fight him over the height (t961u: real 3D sight)
 *   noise    per zone: Bond hidden, a loud burst; the soldier runs to the noise and must recognise + fight Bond the moment
 *            he comes into view (t962u / t963u: no "ghost")
 *   hide     per zone: a silenced hit from behind - he turns to the shot, takes cover, moves up carefully; no round and no
 *            combat before he really sees Bond, no exact knowledge of Bond's spot (t964u)
 *   body (#4), glass / camera (#18), crouch / partial cover / heavy weapon / periphery (#20 #25 #28), steps (#21),
 *   impact (#22), glass line (#26), open door (#27), traces (#30), noise priority (#48), smoke + COOLING + room warning
 *   (#29 #53 #23), the switch ark_combat_ai 0 / 1 (hooks dead, stock AI). */
#include "port_ark_ai_env.h"
#include "game/explosion.h"
extern s_smoketype g_SmokeTypes[];
extern s32 g_PortCav15LastWhy;
extern void doorActivateWrapper(PropRecord *prop);
enum { MT_CENSUS, MT_ELEV, MT_NOISE, MT_HIDE, MT_BODY, MT_GLASS, MT_SEE, MT_STEPS, MT_IMPACT, MT_FIRELINE, MT_DOOR, MT_TRACE, MT_PRIO, MT_SMOKE, MT_TOGGLE, MT_END };
static const char *const kMt[] = { "census", "elev", "noise", "hide", "body", "glass", "see", "steps", "impact", "fireline", "door", "trace", "prio", "smoke", "toggle", "end" };
static struct {
    s32 test, step, k, z, g, g2, tries, tried[160], nTried, dir;
    s32 falls, tA, tB, r0, cnt0, cnt1, firstSee, visRun, dmg0i, ev0, any, ptries, hiZone;
    f32 hi[3], lo[3];
    f32 p[3], q[3], d0, dmin, dmg0;
    ArkTacInfo ti0;
    s32 elevOk[2], elevFail, noiseOk, noiseBad, noiseZones, hidOk, hidBad, hidTurn, hidCover, hidZones;
    s32 bodyOk, glassOk, camOk, camReal, crouchOk, partialOk, partialSkip, weaponOk, periphOk, periphBad, stepRunOk, stepSneakOk, stepBad;
    s32 impactOk, fireLineOk, fireLineSkip, doorOk, doorSkip, traceOk, prioOk, smokeOk, coolOk, toggleOk;
    s32 repass, runMiss, impactRan, haveB, swapDone, elevIdle;
    f32 bhi[3], blo[3];
    PropRecord *prop;
} M = { .g = -1, .g2 = -1, .z = 1 };
static void mFeet(ChrRecord *c, f32 o[3]) { f32 s = SC(); o[0] = c->prop->pos.x / s; o[1] = c->prop->pos.y / s - 22.0f; o[2] = c->prop->pos.z / s; }
static f32 mYaw(ChrRecord *c) { extern f32 getsubroty(Model *); return getsubroty(c->model); }
static f32 mDistB(ChrRecord *c) { f32 b[3]; bondAuth(b); return aqDist2(c, b[0], b[2]); }
static s32 mWasTried(s32 i) { for (s32 q = 0; q < M.nTried; q++) if (M.tried[q] == i) return 1; return 0; }
static void mMark(s32 i) { if (i >= 0 && M.nTried < 160 && !mWasTried(i)) M.tried[M.nTried++] = i; }
/* he stands on his tile (inside its bounds, feet near its floor) */
static s32 mOnFloor(ChrRecord *c)
{
    extern s32 stanTestPointWithinTileBoundsMaybe(StandTile *, f32, f32);
    f32 s = SC(), fy = 0; coord3d q;
    if (!c->prop || !c->prop->stan || !stanTestPointWithinTileBoundsMaybe(c->prop->stan, c->prop->pos.x, c->prop->pos.z)) return 0;
    q = c->prop->pos; q.y += 30.0f * s;
    if (!stanFindTileBelowPos(&q, NULL, &fy) || fabsf(c->prop->pos.y / s - 22.0f - fy / s) > 40.0f) return 0;
    return 1;
}
static s32 mPick(s32 zone, s32 ex)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i]; ArkTacChrInfo o;
        if (i == ex || mWasTried(i) || !aqAlive(c) || !arkTacChrInfo(c, &o) || (zone && o.zone != zone) || o.st != ARK_TAC_IDLE) continue;
        if (c->actiontype == ACT_ANIM || c->actiontype == ACT_ARGH || c->actiontype == ACT_SURRENDER) continue;
        if (!mOnFloor(c)) continue;   /* a reserve chr parked off the level (no real floor under him): no test spot near him */
        return i;
    }
    return -1;
}
static void mInputsOff(void)
{
    extern s32 g_PortTrainA;
    g_PortTrainFire = 0; g_PortTrainA = 0; g_PortGotoActive = 0; g_PortGotoStickX = 0; g_PortGotoStickY = 0;
    g_CurrentPlayer->crouchpos = CROUCH_STAND;
    arkTacTestWeapon(-1);
}
static s32 s_mRan;   /* the checks that ran (GE_ARK_M2_ONLY = a comma list of kMt names: only those, for dev runs) */
static s32 mOn(s32 t) { const char *e = getenv("GE_ARK_M2_ONLY"); return t >= MT_TOGGLE || !e || !e[0] || strstr(e, kMt[t]) != NULL; }
#define MRAN(t) ((s_mRan >> (t)) & 1)
static void mTest(s32 t) { while (t < MT_END && !mOn(t)) t++; s_mRan |= 1 << t; mInputsOff(); M.nTried = 0; arkTacTestQuiet(t != MT_BODY && t != MT_SMOKE && t < MT_TOGGLE); M.test = t; M.step = 0; M.k = 0; M.z = 1; M.g = M.g2 = -1; M.tries = 0; M.ptries = 0; M.dir = 0; M.repass = 0; M.runMiss = 0; K.t = 0; arkTacTestCalmAll(); lg("arkai_m2: --- %s", kMt[t]); }
static void mNextZone(void) { mInputsOff(); M.swapDone = 0; M.haveB = 0; M.elevIdle = 0; M.z++; M.step = 0; M.k = 0; M.g = M.g2 = -1; M.tries = 0; M.dir = 0; K.t = 0; arkTacTestCalmAll(); if (M.z > 3) mTest(M.test + 1); }
/* the next soldier for this check (tries tries, then give up with a log) */
static s32 mRetry(const char *what, s32 maxTries)
{
    mMark(M.g); mMark(M.g2); M.g = M.g2 = -1; M.step = 0; M.k = 0; K.t = 0; mInputsOff();
    if (++M.tries < maxTries) return 1;
    lg("arkai_m2 %s: %s after %d soldiers - skipped", aqZn(M.z), what, M.tries);
    return 0;
}
/* every zone tried without a usable soldier / spot: one more pass over all soldiers (tried list cleared, everyone calm);
 * after that the check is skipped with a log (not counted as run) - the setup, not the AI, found nothing (0 = skipped) */
static s32 mRepass(const char *what)
{
    if (!M.repass) {
        M.repass = 1; M.nTried = 0; M.z = 1; M.tries = 0; M.ptries = 0; M.g = M.g2 = -1; M.step = 0; K.t = 0; mInputsOff(); arkTacTestCalmAll();
        lg("arkai_m2 %s: %s in every zone - second pass over all soldiers", kMt[M.test], what);
        return 1;
    }
    lg("arkai_m2 %s: %s after the second pass - check skipped (test setup)", kMt[M.test], what);
    s_mRan &= ~(1 << M.test);
    return 0;
}
/* gun in hand (1 = ready) */
static s32 mEquip(s32 item)
{
    if (getCurrentPlayerWeaponId(GUNRIGHT) == item) return 1;
    if (!bondinvHasInvItem((ITEM_IDS)item)) bondinvAddInvItem((ITEM_IDS)item);
    set_max_ammo_for_cur_player();
    if ((K.t % 30) == 0) currentPlayerEquipWeaponWrapper(GUNRIGHT, (ITEM_IDS)item);
    return 0;
}
/* Bond somewhere no soldier of the layer can see him (around soldier c, 450..900 auth); 1 = parked */
static s32 mPark(ChrRecord *c)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    f32 f[3], fl = 0; mFeet(c, f);
    for (s32 j = 0; j < 24; j++) {
        f32 a = mYaw(c) + M_PI_F + (j % 8) * (M_TAU_F / 8), r = j < 8 ? 500.0f : j < 16 ? 750.0f : 950.0f; s32 seen = 0;
        if (!placeAt(f[0] + r * sinf(a), f[1] + 60.0f, f[2] + r * cosf(a), &fl) || fabsf(fl - f[1]) > 200.0f) continue;
        for (s32 i = 0; i < g_NumChrSlots && !seen; i++) { ChrRecord *o = &g_ChrSlots[i]; ArkTacChrInfo oi;
            if (aqAlive(o) && arkTacChrInfo(o, &oi) && mDistB(o) < 1600.0f && arkTacRawSee(o)) seen = 1; }
        if (!seen) return 1;
    }
    return 0;
}
/* another soldier of the layer has Bond in his cone with a clear line (he would spoil a one-soldier check) */
static s32 mSeenByOthers(s32 ex)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    for (s32 i = 0; i < g_NumChrSlots; i++) { ChrRecord *o = &g_ChrSlots[i]; ArkTacChrInfo oi;
        if (i != ex && aqAlive(o) && arkTacChrInfo(o, &oi) && mDistB(o) < 1600.0f && aqOffDeg(o) < 100.0f && arkTacRawSee(o)) return 1; }
    return 0;
}
static void mWorld(f32 x, f32 y, f32 z, coord3d *w) { f32 s = SC(); w->x = x * s; w->y = y * s; w->z = z * s; }
static void mRoundsSum(s32 *rounds, s32 *blocked) { ArkTacInfo ti; arkTacInfo(&ti); *rounds = ti.rounds; *blocked = ti.roundsBlockedFired; }

static s32 s_m2Recover;
static void arkaiM2Spec(void)
{
    extern void portConsoleRunLine(const char *line);
    ArkTacChrInfo o;
    ArkTacInfo ti;
    ChrRecord *c = NULL;
    f32 s = SC(), b[3], f[3];
    g_PlayerInvincible = 1;
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    if (M.g >= 0) c = aqChr(M.g);
    {   static f32 lp[3]; static s32 ln = -1; f32 np[3]; bondAuth(np);   /* the game moving Bond (a fall, a push) - logged */
        if (ln == s_placeN && sqrtf((np[0] - lp[0]) * (np[0] - lp[0]) + (np[1] - lp[1]) * (np[1] - lp[1]) + (np[2] - lp[2]) * (np[2] - lp[2])) > 25.0f)
            lg("arkai_m2: Bond moved by the game %.0f %.0f %.0f -> %.0f %.0f %.0f (%s)", lp[0], lp[1], lp[2], np[0], np[1], np[2], kMt[M.test]);
        {   /* a probe spot that is out of the level (no real floor): Bond falls - back to the last steady spot, the check retries */
            static s32 fallN, still; static f32 safe[3]; static s32 haveSafe;
            f32 dy = np[1] - lp[1], mv = fabsf(np[0] - lp[0]) + fabsf(np[2] - lp[2]) + fabsf(dy);
            if (ln == s_placeN && dy < -12.0f) fallN++; else fallN = 0;
            if (!haveSafe && M.test == MT_CENSUS) { safe[0] = np[0]; safe[1] = np[1]; safe[2] = np[2]; haveSafe = 1; }
            if (mv < 1.0f && fabsf(g_CurrentPlayer->field_70 - g_CurrentPlayer->stanHeight) < 5.0f * s) { if (++still >= 60) { safe[0] = np[0]; safe[1] = np[1]; safe[2] = np[2]; haveSafe = 1; } } else still = 0;
            if (fallN >= 4 && haveSafe) {
                f32 fl = 0;
                lg("arkai_m2: Bond falls out of the level at %.0f %.0f %.0f (%s, step %d, soldier %d, last placed at %.0f %.0f %.0f) - back to %.0f %.0f %.0f", np[0], np[1], np[2], kMt[M.test], M.step, M.g, s_lastPlace[0], s_lastPlace[1], s_lastPlace[2], safe[0], safe[1], safe[2]);
                fallN = 0; M.falls++; s_m2Recover = 60;
                /* back onto the last steady floor (a full placement incl. the engine's floor height; the old console teleport
                 * ark_bungee left Bond pinned in the Facility for the rest of the test) */
                if (!placeAt(safe[0], safe[1] + 30.0f, safe[2], &fl)) { lg("arkai_m2: no floor at the safe spot - console teleport"); portConsoleRunLine("ark_bungee"); s_m2Recover = 150; }
                if (M.test == MT_ELEV && M.step == 2) { if (!mRetry("elev: spots out of the level", 14)) { if (M.dir == 0) { M.dir = 1; M.tries = 0; } else mNextZone(); } }
                bondAuth(np);
            }
        }
        lp[0] = np[0]; lp[1] = np[1]; lp[2] = np[2]; ln = s_placeN; }
    if (s_m2Recover > 0) { s_m2Recover--; mInputsOff(); K.t = 0; return; }
    switch (M.test) {
    case MT_CENSUS: {
        s32 n[4] = { 0 }, all = 0;
        for (s32 i = 0; i < 400; i++) { ChrRecord *x = aqChr(i); if (!x) break; if (!aqAlive(x)) continue; all++; if (arkTacChrInfo(x, &o) && o.zone >= 1 && o.zone <= 3) n[o.zone]++; }
        {   s32 off = 0; for (s32 i = 0; i < 400; i++) { ChrRecord *x = aqChr(i); if (!x) break; if (aqAlive(x) && arkTacChrInfo(x, &o) && !mOnFloor(x)) { off++;
                if (off <= 6) lg("arkai_m2: census - chr 0x%x (zone %d) is off the floor at %.0f %.0f %.0f - not used as a test soldier", (u32)(u16)x->chrnum, o.zone, x->prop->pos.x / s, x->prop->pos.y / s, x->prop->pos.z / s); } }
            lg("arkai_m2: census - %d tactical chrs off the floor", off); }
        arkTacInfo(&ti);
        lg("arkai_m2: census - %d live chrs, tactical layer: dam %d facility %d runway %d (active %d, switch %d)", all, n[1], n[2], n[3], ti.active, arkTacCombatOn());
        if (!ti.active) issue("arkai_m2: the tactical layer is not active");
        portConsoleRunLine("ark_ai_debug 1");   /* the overlay on: the COOLING row must show */
        mTest(MT_ELEV); return; }

    case MT_ELEV: {   /* t961u: real 3D sight over a height difference, both ways */
        static const f32 kR[8] = { 140, 200, 270, 350, 440, 540, 650, 780 }, kA[7] = { -0.45f, -0.3f, -0.15f, 0.0f, 0.15f, 0.3f, 0.45f };
        static const f32 kHup[5] = { 110, 200, 320, 480, 700 }, kHdn[5] = { 10, -70, -160, -300, -500 };
        if (M.step == 0) {
            if ((M.g = mPick(M.z, -1)) < 0) {
                if (!M.elevIdle) { M.elevIdle = 1; M.nTried = 0; M.tries = 0; arkTacTestCalmAll(); lg("arkai_m2 %s elev: no idle soldier - everyone calm, tried list cleared, once more", aqZn(M.z)); return; }
                lg("arkai_m2 %s elev: no idle soldier (second try)", aqZn(M.z)); mNextZone(); return; }
            c = aqChr(M.g);
            if (M.dir == 1 && M.hiZone == M.z && M.tries < 3) {   /* the high spot Bond stood on: now a soldier up there, Bond below */
                arkTacTestCalmAll();
                if (arkAiPlace(c, M.hi[0], M.hi[1], M.hi[2])) {
                    f32 fl = 0;
                    lg("arkai_m2 %s elev: soldier 0x%x put on the high spot %.0f %.0f %.0f", aqZn(M.z), (u32)(u16)c->chrnum, M.hi[0], M.hi[1], M.hi[2]);
                    /* the same line the other way round: Bond where the soldier of the "above" check stood */
                    if (placeAt(M.lo[0], M.lo[1] + 30.0f, M.lo[2], &fl) && M.hi[1] - fl >= 60.0f) {
                        f32 dy = fl - M.hi[1];
                        arkTacTestHold(c, M.lo[0], M.lo[2]); mFeet(c, f);
                        if (arkTacRawSee(c) && g_PortCav15LastWhy == 0 && aqOffDeg(c) <= 40.0f) {
                            arkTacTestCalmAll(); arkTacTestHold(c, M.lo[0], M.lo[2]); mRoundsSum(&M.r0, &M.cnt1);
                            M.step = 2; K.t = 0; M.tA = M.tB = -1; bondAuth(b);
                            lg("arkai_m2 %s elev: soldier 0x%x, Bond BELOW him by %.0f auth at %.0f auth (%.0f deg off his facing) - 3D line clear (the swapped spots)",
                               aqZn(M.z), (u32)(u16)c->chrnum, fabsf(dy), aqDist2(c, b[0], b[2]), aqOffDeg(c));
                            return;
                        }
                        lg("arkai_m2 %s elev: swapped spots - no clear line (why %d, c15 %d)", aqZn(M.z), arkTacSeeWhy(c, NULL, NULL), g_PortCav15LastWhy);
                    }
                }
            }
            M.step = 1; M.k = 0; return;
        }
        if (M.step == 1) {
            if (!aqAlive(c)) { if (!mRetry("elev: soldier died", 14)) { if (M.dir == 0) { M.dir = 1; M.tries = 0; } else mNextZone(); } return; }
            mFeet(c, f);
            for (s32 n = 0; n < 24 && M.k < 280; n++, M.k++) {
                f32 a = mYaw(c) + kA[(M.k / 5) % 7], r = kR[(M.k / 35) % 8], h = M.dir == 0 ? kHup[M.k % 5] : kHdn[M.k % 5], fl = 0, dy;
                if (!placeAt(f[0] + r * sinf(a), f[1] + h, f[2] + r * cosf(a), &fl)) continue;
                dy = fl - f[1];
                if (M.dir == 0 ? dy < 60.0f : dy > -60.0f) continue;
                face(f[0], f[1] + 50.0f, f[2]);
                if (!arkTacRawSee(c) || g_PortCav15LastWhy != 0 || aqOffDeg(c) > 40.0f) {   /* the real 3D line (rooms loaded), not the floor-line fallback */
                    extern s32 g_PortCav15LastWhy; static s32 dbg; if (dbg < 30) { f32 od = 0, rg = 0; s32 w = arkTacSeeWhy(c, &od, &rg); dbg++; bondAuth(b);
                        lg("arkai_m2 elev probe: soldier 0x%x feet %.0f %.0f %.0f, Bond %.0f %.0f %.0f dy %.0f, why %d off %.0f rng %.0f c15 %d, floor line %d", (u32)(u16)c->chrnum, f[0], f[1], f[2], b[0], b[1], b[2], dy, w, od, rg, g_PortCav15LastWhy, arkTacFloorSee(c)); }
                    continue; }
                if (M.dir == 0) { bondAuth(M.hi); M.hiZone = M.z; M.lo[0] = f[0]; M.lo[1] = f[1]; M.lo[2] = f[2]; }
                else { bondAuth(M.blo); M.bhi[0] = f[0]; M.bhi[1] = f[1]; M.bhi[2] = f[2]; M.haveB = 1; }   /* for the swapped "above" run */
                arkTacTestCalmAll(); { f32 bb[3]; bondAuth(bb); arkTacTestHold(c, bb[0], bb[2]); } mRoundsSum(&M.r0, &M.cnt1);
                M.step = 2; K.t = 0; M.tA = M.tB = -1; bondAuth(b);
                lg("arkai_m2 %s elev: soldier 0x%x, Bond %s him by %.0f auth at %.0f auth (%.0f deg off his facing) - 3D line clear",
                   aqZn(M.z), (u32)(u16)c->chrnum, M.dir == 0 ? "ABOVE" : "BELOW", fabsf(dy), aqDist2(c, b[0], b[2]), aqOffDeg(c));
                return;
            }
            if (M.k >= 280) { lg("arkai_m2 %s elev: soldier 0x%x has no spot %s him in view", aqZn(M.z), (u32)(u16)c->chrnum, M.dir == 0 ? "above" : "below");
                if (!mRetry(M.dir == 0 ? "elev: no spot above" : "elev: no spot below", 14)) { if (M.dir == 0) { M.dir = 1; M.tries = 0; } else mNextZone(); } }
            return;
        }
        if (M.step == 2) {
            if (!aqInfo(M.g, &o)) { lg("arkai_m2 %s elev: the soldier died", aqZn(M.z)); if (M.dir == 0) { M.dir = 1; M.step = 0; M.g = -1; } else mNextZone(); return; }
            mFeet(c, f); face(f[0], f[1] + 50.0f, f[2]);
            if (arkTacSeeWhy(c, NULL, NULL) == 0) M.visRun++;
            if (KX(1)) M.visRun = arkTacSeeWhy(c, NULL, NULL) == 0;
            if (o.st == ARK_TAC_SUSP && M.tA < 0) M.tA = K.t;
            if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && M.tB < 0) { M.tB = K.t; M.cnt0 = o.rounds; arkTacInfo(&M.ti0); M.any = 0; }
            if (M.tB >= 0 && o.st == ARK_TAC_COMBAT && o.seeNow && !o.blockKind) M.any++;   /* ticks with Bond in sight + a free line since COMBAT */
            if (M.tB >= 0 && o.rounds == M.cnt0 && K.t - M.tB > 5 * TPS && M.any < 3 * TPS && K.t - M.tB <= 12 * TPS) return;   /* he side-stepped / lost him in between: judged on 3 s of free line (max 12 s) */
            if (M.tB >= 0 && (o.rounds > M.cnt0 || K.t - M.tB > 5 * TPS)) {
                arkTacInfo(&ti);
                lg("arkai_m2 %s elev %s: SUSP at %d, COMBAT at %d ticks, rounds after it %d (sight clear %d, fire clear %d), 3D lines blocked/clear/untraceable %d/%d/%d",
                   aqZn(M.z), M.dir == 0 ? "above" : "below", M.tA, M.tB, o.rounds - M.cnt0, o.sightClear, o.fireClear, ti.line3d[0], ti.line3d[1], ti.line3d[2]);
                if (o.rounds > M.cnt0 || o.blockKind) M.elevOk[M.dir]++;
                else { lg("arkai_m2 %s elev %s dbg: see %d block %d act %d action %d mag %d/%d, held line %d act %d burst %d surprise %d glass %d (since COMBAT)", aqZn(M.z), M.dir == 0 ? "above" : "below", o.seeNow, o.blockKind, o.act, c->actiontype, o.magN, o.magMax,
                       ti.roundsHeldLine - M.ti0.roundsHeldLine, ti.roundsHeldAct - M.ti0.roundsHeldAct, ti.roundsHeldBurst - M.ti0.roundsHeldBurst, ti.roundsHeldSurprise - M.ti0.roundsHeldSurprise, ti.roundsHeldGlass - M.ti0.roundsHeldGlass);
                    if (M.any < 3 * TPS) { lg("arkai_m2 %s elev %s: only %d ticks of free line in 12 s - not judged", aqZn(M.z), M.dir == 0 ? "above" : "below", M.any); }
                    else issue("arkai_m2 %s elev %s: the soldier had Bond in sight with a free line for %d ticks but never fired over the height", aqZn(M.z), M.dir == 0 ? "above" : "below", M.any); }
                if (M.dir == 0 && !M.swapDone) { M.dir = 1; M.step = 0; M.g = -1; M.tries = 0; arkTacTestCalmAll(); K.t = 0; return; }
                if (M.dir == 1 && !M.elevOk[0] && M.haveB && !M.swapDone && aqAlive(c)) {   /* no "above" anywhere yet: the found "below" line the other way round - soldier down, Bond up */
                    f32 fl = 0;
                    M.swapDone = 1; arkTacTestCalmAll();
                    if (arkAiPlace(c, M.blo[0], M.blo[1], M.blo[2]) && placeAt(M.bhi[0], M.bhi[1] + 30.0f, M.bhi[2], &fl)) {
                        mFeet(c, f);
                        if (fl - f[1] >= 60.0f) {
                            arkTacTestHold(c, M.bhi[0], M.bhi[2]);
                            if (arkTacRawSee(c) && g_PortCav15LastWhy == 0 && aqOffDeg(c) <= 40.0f) {
                                arkTacTestCalmAll(); arkTacTestHold(c, M.bhi[0], M.bhi[2]); mRoundsSum(&M.r0, &M.cnt1);
                                M.dir = 0; M.step = 2; K.t = 0; M.tA = M.tB = -1; bondAuth(b);
                                lg("arkai_m2 %s elev: soldier 0x%x, Bond ABOVE him by %.0f auth at %.0f auth (%.0f deg off his facing) - 3D line clear (swapped below spots)",
                                   aqZn(M.z), (u32)(u16)c->chrnum, fl - f[1], aqDist2(c, b[0], b[2]), aqOffDeg(c));
                                return;
                            }
                            lg("arkai_m2 %s elev: swapped below spots - no clear line upward (why %d, c15 %d)", aqZn(M.z), arkTacSeeWhy(c, NULL, NULL), g_PortCav15LastWhy);
                        } else lg("arkai_m2 %s elev: swapped below spots - height %.0f too small", aqZn(M.z), fl - f[1]);
                    } else lg("arkai_m2 %s elev: swapped below spots - could not place", aqZn(M.z));
                }
                mNextZone();
                return;
            }
            if (M.tB < 0 && (K.t > 10 * TPS || (M.tA < 0 && K.t > 90 && M.visRun < 10))) {
                f32 offD = 0, rng = 0; s32 why = arkTacSeeWhy(c, &offD, &rng);
                lg("arkai_m2 %s elev: why not: %d (0 sees, 1 invisible, 2 cone, 3 range, 4 fog, 5 line, 6 smoke), %.0f deg off, vision range %.0f auth, Bond %.0f auth, ticks with sight %d",
                   aqZn(M.z), why, offD, rng, mDistB(c), M.visRun);
                if (M.visRun < 45) {   /* he turned away / walked off before he could see: not a sight fault, the next soldier */
                    lg("arkai_m2 %s elev: soldier 0x%x turned away before a sighting - next", aqZn(M.z), (u32)(u16)c->chrnum);
                    if (!mRetry("elev: soldiers turned away", 14)) { if (M.dir == 0) { M.dir = 1; M.tries = 0; } else mNextZone(); }
                    return;
                }
                M.elevFail++;
                issue("arkai_m2 %s elev %s: soldier 0x%x did not see Bond %s him in 10 s (state %s, awareness %.2f, last T %.2f s, periph %d) - no 3D sight",
                      aqZn(M.z), M.dir == 0 ? "above" : "below", (u32)(u16)c->chrnum, M.dir == 0 ? "above" : "below", arkTacStateName(o.st), o.aware, o.lastT_see, o.periph);
                if (M.dir == 0) { M.dir = 1; M.step = 0; M.g = -1; M.tries = 0; arkTacTestCalmAll(); K.t = 0; } else mNextZone();
            }
        }
        return; }

    case MT_NOISE: {   /* t962u / t963u: he hears it, runs there, and sees Bond on the way */
        if (M.step == 0) { if (!mEquip(ITEM_AK47)) { if (K.t > 6 * TPS) { issue("arkai_m2: no AK47 in hand for the noise check"); mTest(MT_HIDE); } return; } M.step = 1; K.t = 0; return; }
        if (M.step == 1) {
            if ((M.g = mPick(M.z, -1)) < 0) { lg("arkai_m2 %s noise: no idle soldier", aqZn(M.z)); mNextZone(); return; }
            M.step = 2; M.k = 0; return;
        }
        if (M.step == 2) {   /* Bond on his level, out of his sight, 280..560 auth away */
            if (!aqAlive(c)) { if (!mRetry("noise: soldier died", 8)) mNextZone(); return; }
            mFeet(c, f);
            for (s32 n = 0; n < 8 && M.k < 48; n++, M.k++) {
                f32 a = mYaw(c) + (M.k % 12) * (M_TAU_F / 12), r = 160.0f + (M.k / 12) * 70.0f, fl = 0;
                if (!placeAt(f[0] + r * sinf(a), f[1] + 40.0f, f[2] + r * cosf(a), &fl) || fabsf(fl - f[1]) > 30.0f) continue;
                if (arkTacRawSee(c) || mSeenByOthers(M.g)) continue;
                arkTacTestCalmAll(); M.step = 3; K.t = 0; M.firstSee = -1; M.visRun = 0; M.tB = -1; M.tA = -1;
                bondAuth(b); M.d0 = aqDist2(c, b[0], b[2]); M.dmin = M.d0;
                arkTacInfo(&M.ti0);
                lg("arkai_m2 %s noise: soldier 0x%x, Bond hidden %.0f auth away - a loud burst", aqZn(M.z), (u32)(u16)c->chrnum, M.d0);
                return;
            }
            if (M.k >= 48) { lg("arkai_m2 %s noise: no hidden spot near soldier 0x%x", aqZn(M.z), (u32)(u16)c->chrnum); if (!mRetry("noise: no hidden spot", 8)) mNextZone(); }
            return;
        }
        if (M.step == 3) {
            f32 d;
            if (!aqInfo(M.g, &o)) { lg("arkai_m2 %s noise: the soldier died", aqZn(M.z)); mNextZone(); return; }
            bondAuth(b); mFeet(c, f); d = aqDist2(c, b[0], b[2]); if (d < M.dmin) M.dmin = d;
            if (K.t < 24) { f32 a = atan2f(b[0] - f[0], b[2] - f[2]); face(b[0] + 80.0f * sinf(a), b[1] - 60.0f, b[2] + 80.0f * cosf(a)); g_PortTrainFire = (K.t % 6) < 3; return; }   /* into the floor, away from him */
            g_PortTrainFire = 0;
            face(f[0], f[1] + 50.0f, f[2]);
            if (o.st != ARK_TAC_IDLE && M.tA < 0) { M.tA = K.t; lg("arkai_m2 %s noise: soldier 0x%x reacts at %d ticks: %s (stimulus %s)", aqZn(M.z), (u32)(u16)c->chrnum, K.t, arkTacStateName(o.st), arkEnvName(o.stimKind)); }
            if (KX(1) || KX(30) || KX(4 * TPS)) { s32 L = 0, st = portArkRtState(&L, NULL); extern s32 lvlGetControlsLockedFlag(void); lg("arkai_m2 %s noise dbg t%d: Bond %.0f %.0f %.0f (room %d), soldier feet %.0f %.0f %.0f (room %d) | rt st %d layer %d, 2A6C %d 2A70 %p, locked %d, facend %d, last place %.0f %.0f %.0f", aqZn(M.z), K.t, b[0], b[1], b[2], g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : -1, f[0], f[1], f[2], c->prop->stan ? (s32)c->prop->stan->room : -1, st, L, (s32)g_CurrentPlayer->field_2A6C, (void *)g_CurrentPlayer->field_2A70, lvlGetControlsLockedFlag(), (s32)facend_phase(), s_lastPlace[0], s_lastPlace[1], s_lastPlace[2]); }
            if (M.tA < 0 && K.t > 4 * TPS) { arkTacInfo(&ti); lg("arkai_m2 %s noise: soldier 0x%x did not react to the burst (%.0f auth; Bond rounds %d, heard loud %d quiet %d, gun %d, dead %d, state %s)", aqZn(M.z), (u32)(u16)c->chrnum, M.d0, ti.playerRounds - M.ti0.playerRounds, ti.hearLoud - M.ti0.hearLoud, ti.hearQuiet - M.ti0.hearQuiet, getCurrentPlayerWeaponId(GUNRIGHT), (s32)g_CurrentPlayer->bonddead, arkTacStateName(o.st)); if (!mRetry("noise: nobody heard it", 6)) mNextZone(); return; }
            {   s32 vis = arkTacRawSee(c) && aqOffDeg(c) < 50.0f && d < 900.0f;
                if (vis) { M.visRun++; if (M.firstSee < 0) { M.firstSee = K.t; lg("arkai_m2 %s noise: Bond comes into his view at %d ticks, %.0f auth, %.0f deg off (state %s, T %.2f s)", aqZn(M.z), K.t, d, aqOffDeg(c), arkTacStateName(o.st), arkTacSeeTime(c, NULL, NULL, NULL)); } }
                else M.visRun = 0;
                if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && M.tB < 0) {
                    M.tB = K.t; M.cnt0 = o.rounds; M.any = 0;
                    lg("arkai_m2 %s noise: COMBAT at %d ticks (%d ticks after Bond came into view, %.0f auth)", aqZn(M.z), K.t, M.firstSee >= 0 ? K.t - M.firstSee : -1, d);
                }
                if (M.tB < 0 && M.visRun > 75) {   /* in clear view right in front of him for 1.25 s and still nothing: a ghost */
                    M.noiseBad++;
                    issue("arkai_m2 %s noise: soldier 0x%x had Bond in clear view in front of him for %d ticks (%.0f auth, state %s, awareness %.2f) without recognising him (ghost)",
                          aqZn(M.z), (u32)(u16)c->chrnum, M.visRun, d, arkTacStateName(o.st), o.aware);
                    mNextZone(); return;
                }
            }
            if (M.tB >= 0 && o.seeNow && !o.blockKind) M.any++;   /* ticks with Bond in sight and a free line since COMBAT */
            if (M.tB >= 0 && o.rounds == M.cnt0 && K.t - M.tB > 4 * TPS && M.any < TPS) {   /* he lost him again (Bond hidden): holding fire is right (no X-ray) */
                lg("arkai_m2 %s noise: recognised on the way (COMBAT), then out of sight again - %d ticks of clear line in 4 s, rounds held (no blind fire)", aqZn(M.z), M.any);
                M.noiseOk++; M.noiseZones |= 1 << M.z; mNextZone(); return;
            }
            if (M.tB >= 0 && (o.rounds > M.cnt0 || K.t - M.tB > 4 * TPS)) {
                lg("arkai_m2 %s noise: fight - %d rounds within %d ticks of COMBAT, came from %.0f to %.0f auth", aqZn(M.z), o.rounds - M.cnt0, K.t - M.tB, M.d0, M.dmin);
                if (o.rounds > M.cnt0) { M.noiseOk++; M.noiseZones |= 1 << M.z; }
                else issue("arkai_m2 %s noise: COMBAT, %d ticks of clear line, but no round in 4 s (see %d, block %d, fire clear %d, action %d, magazine %d/%d)", aqZn(M.z), M.any, o.seeNow, o.blockKind, o.fireClear, o.act, o.magN, o.magMax);
                mNextZone(); return;
            }
            if (K.t > 20 * TPS) { lg("arkai_m2 %s noise: Bond never came into the soldier's view in 20 s (state %s, %.0f -> %.0f auth)", aqZn(M.z), arkTacStateName(o.st), M.d0, M.dmin); if (!mRetry("noise: never came into view", 4)) mNextZone(); }
        }
        return; }

    case MT_HIDE: {   /* t964u: a silenced hit from behind */
        if (M.step == 0) { if (!mEquip(ITEM_WPPKSIL)) { if (K.t > 6 * TPS) { issue("arkai_m2: no silenced PP7 for the hide check"); mTest(MT_BODY); } return; } M.step = 1; K.t = 0; return; }
        if (M.step == 1) { if ((M.g = mPick(M.z, -1)) < 0) { lg("arkai_m2 %s hide: no idle soldier", aqZn(M.z)); mNextZone(); return; } M.step = 2; M.k = 0; return; }
        if (M.step == 2) {
            static const f32 kO[3] = { 0.0f, -0.3f, 0.3f }, kRr[3] = { 220, 300, 380 };
            s32 ok = 0;
            if (!aqAlive(c)) { if (!mRetry("hide: soldier died", 8)) mNextZone(); return; }
            for (s32 j = 0; j < 9 && !ok; j++) ok = aqPlaceRel(c, M_PI_F + kO[j % 3], kRr[j / 3]) && arkTacRawSee(c);
            if (!ok) { lg("arkai_m2 %s hide: no clear spot behind soldier 0x%x", aqZn(M.z), (u32)(u16)c->chrnum); if (!mRetry("hide: no spot behind", 10)) mNextZone(); return; }
            arkTacTestCalmAll(); M.step = 3; K.t = 0; M.dmg0 = c->damage; M.cnt1 = c->numarghs;
            bondAuth(b); lg("arkai_m2 %s hide: Bond %.0f auth behind soldier 0x%x (%.0f deg off his facing), silenced PP7 - one round in his back", aqZn(M.z), aqDist2(c, b[0], b[2]), (u32)(u16)c->chrnum, aqOffDeg(c));
            return;
        }
        if (M.step == 3) {
            if (!aqInfo(M.g, &o)) { lg("arkai_m2 %s hide: the soldier died from the shot", aqZn(M.z)); if (!mRetry("hide: soldier died", 8)) mNextZone(); return; }
            mFeet(c, f); face(f[0], f[1] + 42.0f, f[2]);
            if (K.t < 20) return;
            if (KX(20)) { if (o.st != ARK_TAC_IDLE) { lg("arkai_m2 %s hide: soldier 0x%x not idle (%s) - next", aqZn(M.z), (u32)(u16)c->chrnum, arkTacStateName(o.st)); if (!mRetry("hide: no idle soldier", 10)) mNextZone(); return; }
                arkTacTestHit(c); }   /* the first round hits (a miss would warn him first) */
            if (c->damage > M.dmg0 || c->numarghs != M.cnt1 || c->actiontype == ACT_ARGH) {
                g_PortTrainFire = 0; M.step = 4; K.t = 0; M.tB = -1; M.tA = -1; M.cnt0 = o.rounds; M.any = 0; M.visRun = 0; M.firstSee = -1;
                lg("arkai_m2 %s hide: soldier 0x%x hit (damage %.2f -> %.2f), state %s", aqZn(M.z), (u32)(u16)c->chrnum, M.dmg0, c->damage, arkTacStateName(o.st));
                return;
            }
            if (o.st != ARK_TAC_IDLE && o.st != ARK_TAC_SUSP) { lg("arkai_m2 %s hide: soldier 0x%x turned %s before a hit (state %s, stimulus %s) - next", aqZn(M.z), (u32)(u16)c->chrnum, "busy", arkTacStateName(o.st), arkEnvName(o.stimKind)); if (!mRetry("hide: no clean hit", 8)) mNextZone(); return; }
            if (K.t > 60) { lg("arkai_m2 %s hide: the test round did not register", aqZn(M.z)); if (!mRetry("hide: no hit", 8)) mNextZone(); }
            return;
        }
        if (M.step == 4) {
            s32 vis;
            if (!aqInfo(M.g, &o)) { lg("arkai_m2 %s hide: the soldier died", aqZn(M.z)); mNextZone(); return; }
            bondAuth(b);
            vis = arkTacRawSee(c) && aqOffDeg(c) < 90.0f;
            if (vis) M.visRun++; else M.visRun = 0;
            if (o.st != ARK_TAC_IDLE && M.tA < 0) {
                M.tA = K.t;
                lg("arkai_m2 %s hide: reacts at %d ticks: %s, %.0f deg off Bond, stimulus %s", aqZn(M.z), K.t, arkTacStateName(o.st), aqOffDeg(c), arkEnvName(o.stimKind));
            }
            if (o.hasLk && !M.any && o.st == ARK_TAC_SEARCH) {
                f32 e = sqrtf((o.lkx - b[0]) * (o.lkx - b[0]) + (o.lkz - b[2]) * (o.lkz - b[2]));
                M.any = 1;
                lg("arkai_m2 %s hide: his guess of the shooter's spot is %.0f auth off Bond (distance %.0f)", aqZn(M.z), e, mDistB(c));
                if (e < 2.0f) { M.hidBad++; issue("arkai_m2 %s hide: the soldier knew Bond's exact spot after a silenced hit (%.1f auth)", aqZn(M.z), e); }
            }
            if (aqOffDeg(c) < 60.0f && !(M.hidTurn & (1 << M.z))) { M.hidTurn |= 1 << M.z; lg("arkai_m2 %s hide: turned to the shot at %d ticks (%.0f deg off Bond)", aqZn(M.z), K.t, aqOffDeg(c)); }
            if (o.cover && !(M.hidCover & (1 << M.z))) { M.hidCover |= 1 << M.z; lg("arkai_m2 %s hide: cover phase %d at %d ticks", aqZn(M.z), o.cover, K.t); }
            if (o.st != ARK_TAC_COMBAT && o.st != ARK_TAC_SURPRISE && o.rounds > M.cnt0) { M.hidBad++; issue("arkai_m2 %s hide: %d rounds fired before he saw Bond", aqZn(M.z), o.rounds - M.cnt0); mNextZone(); return; }
            if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && M.tB < 0) {
                M.tB = K.t;
                if (!arkTacRawSee(c)) { M.hidBad++; issue("arkai_m2 %s hide: COMBAT at %d ticks with no line to Bond (clairvoyant)", aqZn(M.z), K.t); mNextZone(); return; }
                lg("arkai_m2 %s hide: COMBAT at %d ticks with real sight (%.0f deg off, %.0f auth)", aqZn(M.z), K.t, aqOffDeg(c), mDistB(c));
                M.hidOk++; M.hidZones |= 1 << M.z; mNextZone(); return;
            }
            if (M.visRun > 200) { M.hidBad++; issue("arkai_m2 %s hide: Bond in clear view %d ticks after the hit and no recognition (state %s, awareness %.2f)", aqZn(M.z), M.visRun, arkTacStateName(o.st), o.aware); mNextZone(); return; }
            if (K.t > 10 * TPS) { lg("arkai_m2 %s hide: no fight in 10 s (state %s, %.0f deg off, line %d) - Bond stayed hidden", aqZn(M.z), arkTacStateName(o.st), aqOffDeg(c), arkTacRawSee(c)); mNextZone(); }
        }
        return; }

    case MT_BODY: {   /* #4: a comrade killed in front of a soldier */
        ChrRecord *a, *bb;
        if (M.step == 0) {
            f32 fb[3];
            if ((M.g2 = mPick(M.z, -1)) < 0 || (M.g = mPick(M.z, M.g2)) < 0) { if (++M.z > 3) { issue("arkai_m2 body: no pair of idle soldiers"); mTest(MT_GLASS); } return; }
            a = aqChr(M.g); bb = aqChr(M.g2); mFeet(bb, fb);
            if (!arkAiPlace(a, fb[0] + 200.0f * sinf(mYaw(bb)), fb[1], fb[2] + 200.0f * cosf(mYaw(bb))) && !arkAiPlace(a, fb[0] + 130.0f * sinf(mYaw(bb)), fb[1], fb[2] + 130.0f * cosf(mYaw(bb)))) { if (!mRetry("body: no room in front", 6)) mTest(MT_GLASS); return; }
            if (!mPark(bb)) lg("arkai_m2 body: no spot out of every soldier's sight - Bond parked anyway");
            arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.step = 1; K.t = 0;
            lg("arkai_m2 %s body: soldier 0x%x put 200 auth in front of soldier 0x%x", aqZn(M.z), (u32)(u16)a->chrnum, (u32)(u16)bb->chrnum);
            return;
        }
        a = aqChr(M.g); bb = aqChr(M.g2);
        if (M.step == 1) { if (K.t < 30) return; arkTacTestKill(a); M.step = 2; K.t = 0; return; }
        if (!aqInfo(M.g2, &o)) { lg("arkai_m2 body: the witness died"); mTest(MT_GLASS); return; }
        if (o.bodies > 0) {
            arkTacInfo(&ti);
            lg("arkai_m2 %s body: soldier 0x%x found the body at %d ticks - state %s, cover %d, alarm waves %d, guards warned %d, rooms covered %d",
               aqZn(M.z), (u32)(u16)bb->chrnum, K.t, arkTacStateName(o.st), o.cover, ti.radioSent - M.ti0.radioSent, ti.radioRecv - M.ti0.radioRecv, ti.secures - M.ti0.secures);
            if (K.t < 90) return;   /* watch the cover / warning a moment */
            M.bodyOk++; mTest(MT_GLASS); return;
        }
        if (K.t > 8 * TPS) { lg("arkai_m2 body: soldier 0x%x did not notice the body (state %s)", (u32)(u16)bb->chrnum, arkTacStateName(o.st)); if (!mRetry("body: never noticed", 5)) { issue("arkai_m2 body: no soldier ever noticed a body in front of him"); mTest(MT_GLASS); } }
        return; }

    case MT_GLASS: {   /* #18: a pane / a camera shot nearby (the stock engine hooks) */
        coord3d w;
        if (M.step == 0) {
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3) { issue("arkai_m2 glass: no idle soldier"); mTest(MT_SEE); } return; }
            c = aqChr(M.g); if (!mPark(c)) lg("arkai_m2 glass: Bond parked anyway");
            arkTacTestCalmAll(); mFeet(c, f);
            M.p[0] = f[0] + 260.0f * sinf(mYaw(c) + 0.5f); M.p[1] = f[1] + 40.0f; M.p[2] = f[2] + 260.0f * cosf(mYaw(c) + 0.5f);
            mWorld(M.p[0], M.p[1], M.p[2], &w); portArkEnvGlass(&w);
            lg("arkai_m2 %s glass: a pane breaks 260 auth from soldier 0x%x", aqZn(M.z), (u32)(u16)c->chrnum);
            M.step = 1; K.t = 0; return;
        }
        if (M.step == 1) {
            if (!aqInfo(M.g, &o)) { mTest(MT_SEE); return; }
            if (o.stimKind == ARK_EV_GLASS && o.st == ARK_TAC_SUSP) { lg("arkai_m2 glass: soldier reacts at %d ticks (SUSP, glass)", K.t); M.glassOk++; M.step = 2; K.t = 0; arkTacTestCalmAll(); M.g = -1; return; }
            if (K.t > 3 * TPS) { issue("arkai_m2 glass: no reaction to a pane breaking 260 auth away (state %s, stimulus %s)", arkTacStateName(o.st), arkEnvName(o.stimKind)); M.step = 2; K.t = 0; M.g = -1; }
            return;
        }
        if (M.step == 2) {   /* a camera: the nearest live CCTV to an idle soldier */
            PropRecord *best = NULL; f32 bd = 1e9f; s32 bg = -1;
            for (PropRecord *p = chrpropGetActiveTail(); p; p = p->prev) {
                if (p->type != PROP_TYPE_OBJ || !p->obj || p->obj->type != PROPDEF_CCTV) continue;
                for (s32 i = 0; i < 400; i++) { ChrRecord *x = aqChr(i); if (!x) break; if (!aqAlive(x) || !arkTacChrInfo(x, &o) || o.st != ARK_TAC_IDLE) continue;
                    { f32 d = aqDist2(x, p->pos.x / s, p->pos.z / s); if (d < bd && d < 650.0f) { bd = d; best = p; bg = i; } } }
            }
            M.camReal = best != NULL;
            if (!best) {   /* no live camera near a soldier: the hook with another object close by */
                if ((bg = mPick(0, -1)) >= 0) for (PropRecord *p = chrpropGetActiveTail(); p; p = p->prev) {
                    if (p->type != PROP_TYPE_OBJ || !p->obj) continue;
                    { f32 d = aqDist2(aqChr(bg), p->pos.x / s, p->pos.z / s); if (d > 80.0f && d < 380.0f) { best = p; bd = d; break; } } }
            }
            if (!best) { issue("arkai_m2 camera: no object near any soldier for the camera hook"); mTest(MT_SEE); return; }
            M.g = bg; c = aqChr(bg); if (!mPark(c)) lg("arkai_m2 camera: Bond parked anyway");
            arkTacTestCalmAll(); portArkEnvCamera(best);
            lg("arkai_m2 camera: %s %.0f auth from soldier 0x%x is shot", M.camReal ? "a live CCTV camera" : "(no camera near a soldier) an object", bd, (u32)(u16)c->chrnum);
            M.step = 3; K.t = 0; return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_SEE); return; }
        if (o.stimKind == ARK_EV_CAMERA && o.st == ARK_TAC_SUSP) { lg("arkai_m2 camera: soldier reacts at %d ticks", K.t); M.camOk++; mTest(MT_SEE); return; }
        if (K.t > 3 * TPS) { issue("arkai_m2 camera: no reaction (state %s, stimulus %s)", arkTacStateName(o.st), arkEnvName(o.stimKind)); mTest(MT_SEE); }
        return; }

    case MT_SEE: {   /* #20 crouch / partial cover, #28 weapon, #25 periphery */
        if (M.step == 0) {
            s32 ok = 0;
            if (M.ptries && M.crouchOk) { M.step = 2; M.g = mPick(M.z, -1); if (M.g < 0) { if (++M.z > 3) { issue("arkai_m2 see: no idle soldier"); mTest(MT_STEPS); } } return; }
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3) { issue("arkai_m2 see: no idle soldier"); mTest(MT_STEPS); } return; }
            c = aqChr(M.g);
            for (s32 j = 0; j < 4 && !ok; j++) ok = aqPlaceRel(c, 0.0f, 300.0f - 50.0f * j) && arkTacRawSee(c);
            if (!ok) { mRetry("see: no spot in front", 30); return; }
            arkTacTestCalmAll();
            {   s32 pe, po, pa; f32 tS, tC, tH, tRk, tUn, tPk;
                g_CurrentPlayer->crouchpos = CROUCH_STAND; tS = arkTacSeeTime(c, &pe, &po, &pa);
                g_CurrentPlayer->crouchpos = CROUCH_SQUAT; tC = arkTacSeeTime(c, &pe, &po, &pa);
                g_CurrentPlayer->crouchpos = CROUCH_HALF;  tH = arkTacSeeTime(c, &pe, &po, &pa);
                g_CurrentPlayer->crouchpos = CROUCH_STAND;
                arkTacTestWeapon(ITEM_ROCKETLAUNCH); tRk = arkTacSeeTime(c, NULL, NULL, NULL);
                arkTacTestWeapon(ITEM_WPPK); tPk = arkTacSeeTime(c, NULL, NULL, NULL);
                arkTacTestWeapon(ITEM_UNARMED); tUn = arkTacSeeTime(c, NULL, NULL, NULL);
                arkTacTestWeapon(-1);
                lg("arkai_m2 see: soldier 0x%x, Bond %.0f auth in front - detection T standing %.2f s, half crouch %.2f, squatting %.2f; rocket launcher %.2f, pistol %.2f, unarmed %.2f",
                   (u32)(u16)c->chrnum, mDistB(c), tS, tH, tC, tRk, tPk, tUn);
                if (tS > 0 && tC >= 1.8f * tS && tH > tS) M.crouchOk++; else issue("arkai_m2 see: crouching does not delay detection (stand %.2f, half %.2f, squat %.2f)", tS, tH, tC);
                if (tRk > 0 && tRk < tPk && tPk < tUn) M.weaponOk++; else issue("arkai_m2 see: a heavy weapon is not noticed faster (rocket %.2f, pistol %.2f, unarmed %.2f)", tRk, tPk, tUn); }
            M.step = 1; M.k = 0; K.t = 0; return;
        }
        if (M.step == 1) {   /* partial cover: a spot where only his upper body shows */
            mFeet(c, f);
            for (s32 n = 0; n < 10 && M.k < 80; n++, M.k++) {
                f32 a = mYaw(c) + ((M.k % 10) - 4.5f) * 0.08f, r = 150.0f + (M.k / 10) * 60.0f, fl = 0; s32 pe, po, pa; f32 tP;
                if (!placeAt(f[0] + r * sinf(a), f[1] + 40.0f, f[2] + r * cosf(a), &fl) || fabsf(fl - f[1]) > 40.0f) continue;
                face(f[0], f[1] + 50.0f, f[2]);
                if (!arkTacRawSee(c)) continue;
                tP = arkTacSeeTime(c, &pe, &po, &pa);
                if (!pa) continue;
                lg("arkai_m2 see: partial cover at %.0f auth: only head and shoulders show - T %.2f s", r, tP);
                M.partialOk++; break;
            }
            if (M.partialOk || M.k >= 80) { if (!M.partialOk) { M.partialSkip++; lg("arkai_m2 see: no low cover spot in front of soldier 0x%x - partial cover live check skipped", (u32)(u16)c->chrnum); }
                M.step = 2; K.t = 0; M.k = 0; }
            return;
        }
        if (M.step == 2) {   /* periphery: Bond 70 deg off - SUSP first, he turns, then combat */
            s32 ok = 0, pe = 0; f32 tF, tP;
            if (!aqAlive(c)) { mTest(MT_STEPS); return; }
            for (s32 j = 0; j < 3 && !ok; j++) ok = aqPlaceRel(c, 0.0f, 260.0f - 40.0f * j) && arkTacRawSee(c);
            tF = ok ? arkTacSeeTime(c, NULL, NULL, NULL) : 0;
            ok = 0;
            {   static const f32 kA[3] = { 1.22f, 1.10f, 1.31f }; s32 nPl = 0;
                for (s32 j = 0; j < 24 && !ok; j++) { if (!aqPlaceRel(c, (j & 1 ? -1.0f : 1.0f) * kA[(j / 2) % 3], j < 18 ? 260.0f - 55.0f * (j / 6) : 330.0f)) continue; nPl++; ok = arkTacRawSee(c); }
                if (!ok) lg("arkai_m2 see: soldier 0x%x: %d of 24 side spots on his floor, none in his line of sight", (u32)(u16)c->chrnum, nPl); }
            if (!ok) { lg("arkai_m2 see: no peripheral spot - next soldier"); mMark(M.g); M.g = -1; M.step = 0; if (++M.ptries > 16 && !mRepass("no peripheral spot")) mTest(MT_STEPS); return; }
            tP = arkTacSeeTime(c, &pe, NULL, NULL);
            lg("arkai_m2 see: T straight ahead %.2f s, 70 deg off %.2f s (peripheral %d)", tF, tP, pe);
            if (!(pe && tP > tF)) issue("arkai_m2 see: 70 deg off is not slower than straight ahead (%.2f vs %.2f, peripheral %d)", tP, tF, pe);
            arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.step = 3; K.t = 0; M.tA = M.tB = -1; return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_STEPS); return; }
        if (o.st == ARK_TAC_SUSP && M.tA < 0) M.tA = K.t;
        if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && M.tB < 0) M.tB = K.t;
        if (M.tB >= 0 || K.t > 6 * TPS) {
            arkTacInfo(&ti);
            lg("arkai_m2 see: peripheral sighting - SUSP at %d, COMBAT at %d ticks, awareness capped %d times", M.tA, M.tB, ti.periphCapped - M.ti0.periphCapped);
            if (M.tB >= 0 && (M.tA < 0 || M.tA > M.tB)) { M.periphBad++; issue("arkai_m2 see: a peripheral sighting went straight to combat (SUSP %d, COMBAT %d)", M.tA, M.tB); }
            else if (M.tA >= 0) M.periphOk++;
            else issue("arkai_m2 see: no reaction to Bond 70 deg off in 6 s");
            mTest(MT_STEPS);
        }
        return; }

    case MT_STEPS: {   /* #21: running behind him is heard, sneaking is not */
        ArkEnvInfo ei;
        if (M.step == 0 || M.step == 3) {
            s32 ok = 0;
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3) { issue("arkai_m2 steps: no idle soldier"); mTest(MT_IMPACT); } return; }
            c = aqChr(M.g);
            for (s32 j = 0; j < 3 && !ok; j++) { ok = aqPlaceRel(c, M_PI_F, 300.0f - 30.0f * j) && arkTacRawSee(c); }
            if (!ok) { mMark(M.g); M.g = -1; if (++M.tries > 12) { M.tries = 0; if (++M.z > 3) { issue("arkai_m2 steps: no clear run-up behind a soldier"); mTest(MT_IMPACT); } } return; }
            mFeet(c, f); face(f[0], f[1] + 40.0f, f[2]);
            arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.step++; K.t = 0; M.d0 = mDistB(c);
            lg("arkai_m2 steps: Bond %.0f auth behind soldier 0x%x - %s", M.d0, (u32)(u16)c->chrnum, M.step == 1 ? "runs up" : "sneaks up crouched");
            return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_IMPACT); return; }
        mFeet(c, f); face(f[0], f[1] + 40.0f, f[2]);
        if (M.step == 4 && K.t < 40) {   /* the crouch settles first (the stand -> squat blend still counts as standing steps) */
            mInputsOff(); g_CurrentPlayer->crouchpos = CROUCH_SQUAT;
            if (KX(39)) { arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.d0 = mDistB(c); }
            return;
        }
        g_PortGotoActive = 1;
        if (M.step == 1) { g_PortGotoStickY = 80; g_CurrentPlayer->crouchpos = CROUCH_STAND; }
        else { g_PortGotoStickY = 22; g_CurrentPlayer->crouchpos = CROUCH_SQUAT; }
        arkEnvInfo(&ei);
        if (mDistB(c) < 70.0f || K.t > (M.step == 1 ? 3 * TPS : 6 * TPS + 40) || (M.step == 1 && o.stimKind == ARK_EV_STEP)) {
            arkTacInfo(&ti); mInputsOff();
            lg("arkai_m2 steps (%s): %d ticks, %.0f -> %.0f auth, Bond speed max %.2f auth/tick (now %.2f), steps heard %d silent %d, state %s, stimulus %s, %.0f deg off",
               M.step == 1 ? "run" : "sneak", K.t, M.d0, mDistB(c), ei.bondSpeedMax, ei.bondSpeed, ti.stepsHeard - M.ti0.stepsHeard, ti.stepsSilent - M.ti0.stepsSilent, arkTacStateName(o.st), arkEnvName(o.stimKind), aqOffDeg(c));
            bondAuth(b); lg("arkai_m2 steps dbg: Bond %.0f %.0f %.0f (room %d), soldier %.0f %.0f %.0f, places %d", b[0], b[1], b[2], g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : -1, f[0], f[1], f[2], s_placeN);
            if (M.step == 1 && o.stimKind != ARK_EV_STEP && M.d0 - mDistB(c) < 120.0f) {   /* Bond got stuck on the way (geometry): no run, the next soldier */
                lg("arkai_m2 steps: Bond did not get a run going (%.0f auth) - next soldier", M.d0 - mDistB(c)); mMark(M.g); M.g = -1; M.step = 0; arkTacTestCalmAll();
                if (++M.ptries > 8) { issue("arkai_m2 steps: Bond never got a free run-up behind a soldier"); mTest(MT_IMPACT); } K.t = 0; return; }
            if (M.step == 1 && o.stimKind != ARK_EV_STEP && ++M.runMiss < 3) {   /* one run-up can end in a dead angle / a loud room: the next soldier (3 tries) */
                lg("arkai_m2 steps: run-up %d not heard - next soldier", M.runMiss); mMark(M.g); M.g = -1; M.step = 0; arkTacTestCalmAll(); K.t = 0; return; }
            if (M.step == 1) { if (o.stimKind == ARK_EV_STEP) M.stepRunOk++; else issue("arkai_m2 steps: Bond running up behind a soldier was not heard (3 soldiers)"); M.step = 3; M.g = -1; arkTacTestCalmAll(); }
            else { if (o.stimKind != ARK_EV_STEP && ti.stepsHeard == M.ti0.stepsHeard) M.stepSneakOk++; else { M.stepBad++; issue("arkai_m2 steps: Bond sneaking crouched was heard (state %s, stimulus %s, steps heard %d)", arkTacStateName(o.st), arkEnvName(o.stimKind), ti.stepsHeard - M.ti0.stepsHeard); } mTest(MT_IMPACT); }
            K.t = 0;
        }
        return; }

    case MT_IMPACT: {   /* #22: a silenced round beside him */
        if (M.step == 0) { if (!mEquip(ITEM_WPPKSIL)) { if (K.t > 6 * TPS) mTest(MT_FIRELINE); return; } M.step = 1; K.t = 0; return; }
        if (M.step == 1) {
            s32 ok = 0;
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3 && !mRepass("no idle soldier")) mTest(MT_FIRELINE); return; }
            c = aqChr(M.g);
            for (s32 j = 0; j < 6 && !ok; j++) ok = aqPlaceRel(c, M_PI_F + (j & 1 ? -0.4f : 0.4f), 320.0f - 40.0f * (j >> 1)) && arkTacRawSee(c);   /* both sides behind him */
            if (!ok) { mMark(M.g); M.g = -1; if (++M.tries > 12) { M.tries = 0; if (++M.z > 3 && !mRepass("no spot")) mTest(MT_FIRELINE); } return; }
            arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.step = 2; K.t = 0; M.dmg0 = c->damage; M.impactRan = 1; return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_FIRELINE); return; }
        if (M.step == 2) {
            f32 dx, dz, l; mFeet(c, f); bondAuth(b);
            dx = f[0] - b[0]; dz = f[2] - b[2]; l = sqrtf(dx * dx + dz * dz); if (l < 1) l = 1;
            face(f[0] + (-dz / l) * 30.0f, f[1] + 30.0f, f[2] + (dx / l) * 30.0f);
            if (K.t < 15) return;
            g_PortTrainFire = K.t < 18;
            if (K.t < 20) return;
            M.step = 3; K.t = 0; return;
        }
        if (o.flinches > 0 || o.stimKind == ARK_EV_IMPACT) {
            if (K.t < 60) return;
            lg("arkai_m2 impact: a silenced round beside soldier 0x%x - flinches %d, state %s, stimulus %s, %.0f deg off Bond, suppression %.2f", (u32)(u16)c->chrnum, o.flinches, arkTacStateName(o.st), arkEnvName(o.stimKind), aqOffDeg(c), o.supp);
            if (c->damage > M.dmg0) lg("arkai_m2 impact: (the round hit him)");
            M.impactOk++; mTest(MT_FIRELINE); return;
        }
        if (K.t > 2 * TPS) { arkTacInfo(&ti); mFeet(c, f); bondAuth(b); lg("arkai_m2 impact: no reaction (state %s, stimulus %s, Bond rounds %d, weapon %d, Bond %.0f %.0f %.0f, soldier %.0f %.0f %.0f, supp %.2f) - next soldier", arkTacStateName(o.st), arkEnvName(o.stimKind), ti.playerRounds - M.ti0.playerRounds, getCurrentPlayerWeaponId(GUNRIGHT), b[0], b[1], b[2], f[0], f[1], f[2], o.supp); mMark(M.g); M.g = -1; M.step = 1; if (++M.ptries > 6) { issue("arkai_m2 impact: no soldier flinched at a silenced round beside him"); mTest(MT_FIRELINE); } }
        return; }

    case MT_FIRELINE: {   /* #26: seen through glass, not shot through it */
        if (M.step == 0) {
            s32 n = 0;
            for (PropRecord *p = chrpropGetActiveTail(); p; p = p->prev) {
                ObjectRecord *ob; f32 gx, gy, gz;
                if (p->type != PROP_TYPE_OBJ || !(ob = p->obj) || (ob->type != PROPDEF_GLASS && ob->type != PROPDEF_TINTED_GLASS) || !objIsHealthy(ob)) continue;
                if (n++ < M.k) continue;
                M.k++;
                gx = p->pos.x / s; gy = p->pos.y / s; gz = p->pos.z / s;
                for (s32 i = 0; i < 400; i++) { ChrRecord *x = aqChr(i); f32 d, fx[3], ux, uz, fl = 0;
                    if (!x) break;
                    if (!aqAlive(x) || !arkTacChrInfo(x, &o) || o.st != ARK_TAC_IDLE) continue;
                    d = aqDist2(x, gx, gz); if (d < 120.0f || d > 650.0f) continue;
                    mFeet(x, fx); ux = (gx - fx[0]) / d; uz = (gz - fx[2]) / d;
                    if (!placeAt(gx + ux * 70.0f, gy + 30.0f, gz + uz * 70.0f, &fl) || fabsf(fl - fx[1]) > 60.0f) continue;
                    face(fx[0], fx[1] + 50.0f, fx[2]);
                    { s32 sight = 0, fire = arkTacTestFireLine(x, &sight);
                      if (!sight || aqOffDeg(x) > 45.0f) continue;
                      lg("arkai_m2 fireline: soldier 0x%x, Bond 70 auth behind a pane %.0f auth from him: sight %d, fire line %d", (u32)(u16)x->chrnum, d, sight, fire);
                      if (fire) { lg("arkai_m2 fireline: (the line passes beside the pane)"); continue; }
                      M.g = i; M.step = 1; K.t = 0; M.any = 0; arkTacTestCalmAll(); mRoundsSum(&M.r0, &M.cnt1); arkTacInfo(&M.ti0); return; }
                }
                return;   /* the next pane next tick */
            }
            M.fireLineSkip++; lg("arkai_m2 fireline: no pane with a soldier on the other side in view (%d panes) - glass line check skipped", n); mTest(MT_DOOR); return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_DOOR); return; }
        if (o.blockKind == 3) M.any = 1;
        if (K.t < 8 * TPS) return;
        arkTacInfo(&ti);
        lg("arkai_m2 fireline: 8 s behind the glass - state %s, block kind %d, his rounds %d (blocked %d), rounds held at the glass %d",
           arkTacStateName(o.st), o.blockKind, o.rounds, o.roundsBlocked, ti.roundsHeldGlass - M.ti0.roundsHeldGlass);
        if (ti.roundsBlockedFired > M.ti0.roundsBlockedFired) issue("arkai_m2 fireline: %d rounds fired into the glass", ti.roundsBlockedFired - M.ti0.roundsBlockedFired);
        else if (M.any || ti.roundsHeldGlass > M.ti0.roundsHeldGlass) M.fireLineOk++;
        else if (++M.tries < 4) { lg("arkai_m2 fireline: he never held at the glass (block kind %d) - the next pane", o.blockKind); M.g = -1; M.step = 0; K.t = 0; arkTacTestCalmAll(); return; }
        else issue("arkai_m2 fireline: no soldier ever held his fire at a pane with Bond in view behind it");
        mTest(MT_DOOR); return; }

    case MT_DOOR: {   /* #27: a door Bond left open */
        if (M.step == 0) {
            s32 n = 0;
            for (PropRecord *p = chrpropGetActiveTail(); p; p = p->prev) {
                DoorRecord *d; f32 dx, dy, dz;
                if (p->type != PROP_TYPE_DOOR || !(d = p->door) || d->openPosition > 0.0f) continue;
                if (n++ < M.k) continue;
                M.k++;
                dx = p->pos.x / s; dy = p->pos.y / s; dz = p->pos.z / s;
                for (s32 i = 0; i < 400; i++) { ChrRecord *x = aqChr(i); f32 dd, fx[3], fl = 0; s32 ok = 0;
                    if (!x) break;
                    if (!aqAlive(x) || !arkTacChrInfo(x, &o) || o.st != ARK_TAC_IDLE) continue;
                    dd = aqDist2(x, dx, dz); if (dd < 100.0f || dd > 280.0f) continue;
                    mFeet(x, fx); if (fabsf(fx[1] - (dy - 60.0f)) > 120.0f && fabsf(fx[1] - dy) > 120.0f) continue;
                    { f32 da = atan2f(dx - fx[0], dz - fx[2]) - mYaw(x); while (da > M_PI_F) da -= M_TAU_F; while (da < -M_PI_F) da += M_TAU_F; if (fabsf(da) > 0.8f) continue; }   /* the door in front of him */
                    for (s32 j = 0; j < 8 && !ok; j++) { f32 a = j * (M_TAU_F / 8);
                        ok = placeAt(dx + 55.0f * sinf(a), fx[1] + 40.0f, dz + 55.0f * cosf(a), &fl) && fabsf(fl - fx[1]) < 60.0f && !arkTacRawSee(x); }
                    if (!ok) continue;
                    M.g = i; M.prop = p; arkTacTestCalmAll(); doorActivateWrapper(p);
                    lg("arkai_m2 door: Bond opens a door %.0f auth from soldier 0x%x (out of his sight)", dd, (u32)(u16)x->chrnum);
                    M.step = 1; K.t = 0; return;
                }
                return;
            }
            M.doorSkip++; lg("arkai_m2 door: no closed door near an idle soldier (%d doors) - skipped", n); mTest(MT_TRACE); return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_TRACE); return; }
        if (M.step == 1 && K.t > 40) { mPark(c); M.step = 2; arkTacInfo(&M.ti0); }   /* he walks off and leaves it open */
        arkTacInfo(&ti);
        if (o.stimKind == ARK_EV_DOOR || (M.step == 2 && ti.stims[ARK_EV_DOOR] > M.ti0.stims[ARK_EV_DOOR])) { ArkEnvInfo ei; arkEnvInfo(&ei); lg("arkai_m2 door: %s looks at the open door at %d ticks (state %s; doors tracked %d, Bond opened %d)", o.stimKind == ARK_EV_DOOR ? "the soldier" : "a soldier nearby", K.t, arkTacStateName(o.st), ei.doorsTracked, ei.doorOpens); M.doorOk++; mTest(MT_TRACE); return; }
        if (K.t > 9 * TPS) { ArkEnvInfo ei; arkEnvInfo(&ei); lg("arkai_m2 door: no look in 9 s (state %s, door open %.2f, doors tracked %d, Bond opened %d, door events %d) - next door", arkTacStateName(o.st), M.prop && M.prop->door ? M.prop->door->openPosition : -1.0f, ei.doorsTracked, ei.doorOpens, ei.pushed[ARK_EV_DOOR]);
            M.step = 0; M.g = -1; if (++M.tries > 6) { issue("arkai_m2 door: no soldier looked at a door Bond left open"); mTest(MT_TRACE); } }
        return; }

    case MT_TRACE: {   /* #30: fresh bullet holes in his view */
        if (M.step == 0) {
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3) { issue("arkai_m2 trace: no idle soldier"); mTest(MT_PRIO); } return; }
            c = aqChr(M.g); if (!mPark(c)) lg("arkai_m2 trace: Bond parked anyway");
            arkTacTestCalmAll(); mFeet(c, f);
            {   /* a spot without older holes (the env keeps one trace per 40 auth for 10 s - old ones from the earlier checks are already noticed) */
                static const f32 kTr[4] = { 200.0f, 260.0f, 150.0f, 320.0f }, kTa[3] = { 0.0f, 0.3f, -0.3f };
                s32 id0 = arkEnvGet(0) ? arkEnvGet(0)->id : 0, pushed = 0;
                for (s32 q = 0; q < 12 && !pushed; q++) { f32 r = kTr[q / 3], a = mYaw(c) + kTa[q % 3];
                    for (s32 j = 0; j < 3; j++) arkEnvTrace(f[0] + (r + 12.0f * j) * sinf(a), f[1] + 30.0f, f[2] + (r + 12.0f * j) * cosf(a));
                    pushed = arkEnvGet(0) && arkEnvGet(0)->id != id0;
                    if (pushed) lg("arkai_m2 trace: three fresh holes %.0f auth in front of soldier 0x%x (%.0f deg)", r, (u32)(u16)c->chrnum, kTa[q % 3] * 57.29578f); }
                if (!pushed) lg("arkai_m2 trace: only old holes in front of soldier 0x%x", (u32)(u16)c->chrnum); }
            M.step = 1; K.t = 0; return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_PRIO); return; }
        if (o.stimKind == ARK_EV_TRACE) { lg("arkai_m2 trace: soldier notices the holes at %d ticks (state %s)", K.t, arkTacStateName(o.st)); M.traceOk++; mTest(MT_PRIO); return; }
        if (K.t > 6 * TPS) { lg("arkai_m2 trace: not noticed (state %s) - next soldier", arkTacStateName(o.st)); mMark(M.g); M.g = -1; M.step = 0; if (++M.tries > 4) { issue("arkai_m2 trace: no soldier noticed fresh holes in front of him"); mTest(MT_PRIO); } }
        return; }

    case MT_PRIO: {   /* #48: an explosion beats glass; glass then cannot pull him back */
        coord3d w;
        if (M.step == 0) {
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3) { issue("arkai_m2 prio: no idle soldier"); mTest(MT_SMOKE); } return; }
            c = aqChr(M.g); if (!mPark(c)) lg("arkai_m2 prio: Bond parked anyway");
            arkTacTestCalmAll(); mFeet(c, f);
            M.p[0] = f[0] + 250.0f * sinf(mYaw(c) + 1.2f); M.p[1] = f[1] + 30.0f; M.p[2] = f[2] + 250.0f * cosf(mYaw(c) + 1.2f);
            {   s32 ok = 0; f32 fl = 0, bk[3]; bondAuth(bk);
                for (s32 j = 0; j < 8 && !ok; j++) { f32 a = mYaw(c) - 1.6f + j * 0.8f, r = j < 4 ? 450.0f : 320.0f; coord3d q; StandTile *tl;
                    q.x = (f[0] + r * sinf(a)) * s; q.y = (f[1] + 60.0f) * s; q.z = (f[2] + r * cosf(a)) * s;
                    tl = stanFindTileBelowPos(&q, NULL, &fl);
                    if (tl && fabsf(fl / s - f[1]) < 60.0f) { M.q[0] = q.x / s; M.q[1] = fl / s; M.q[2] = q.z / s; ok = 1; } }
                if (!ok) { M.q[0] = f[0] + 450.0f * sinf(mYaw(c) - 1.6f); M.q[1] = f[1]; M.q[2] = f[2] + 450.0f * cosf(mYaw(c) - 1.6f); } }
            mWorld(M.p[0], M.p[1], M.p[2], &w); portArkEnvGlass(&w);
            M.step = 1; K.t = 0; return;
        }
        if (!aqInfo(M.g, &o)) { mTest(MT_SMOKE); return; }
        if (M.step == 1 && K.t < 40 && (o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE)) { lg("arkai_m2 prio: soldier 0x%x saw Bond - next", (u32)(u16)c->chrnum); mMark(M.g); M.g = -1; M.step = 0; K.t = 0; arkTacTestCalmAll(); if (++M.tries > 5) { issue("arkai_m2 prio: every soldier saw Bond"); mTest(MT_SMOKE); } return; }
        if (M.step >= 2 && (o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && o.seeNow) {   /* he found Bond himself: a fight, not a stimulus choice */
            lg("arkai_m2 prio: soldier 0x%x saw Bond (step %d) - next", (u32)(u16)c->chrnum, M.step); mMark(M.g); M.g = -1; M.step = 0; K.t = 0; arkTacTestCalmAll();
            if (++M.tries > 5) { issue("arkai_m2 prio: every soldier saw Bond"); mTest(MT_SMOKE); } return; }
        if (M.step == 1 && K.t >= 40) {
            lg("arkai_m2 prio: after the glass: state %s, stimulus %s - now an explosion on the other side", arkTacStateName(o.st), arkEnvName(o.stimKind));
            mWorld(M.q[0], M.q[1], M.q[2], &w); portArkEnvExplosion(&w, 13); M.d0 = aqDist2(c, M.q[0], M.q[2]); M.step = 2; K.t = 0; return;
        }
        if (M.step == 2 && K.t >= 60) {
            lg("arkai_m2 prio: after the explosion: state %s, stimulus %s - glass again", arkTacStateName(o.st), arkEnvName(o.stimKind));
            arkTacInfo(&M.ti0); mWorld(M.p[0] + 20.0f, M.p[1], M.p[2], &w); portArkEnvGlass(&w); M.step = 3; K.t = 0; return;
        }
        if (M.step == 3 && K.t >= 4 * TPS) {
            arkTacInfo(&ti);
            lg("arkai_m2 prio: 4 s later: state %s, stimulus %s, %.0f -> %.0f auth from the blast, low stimuli ignored %d", arkTacStateName(o.st), arkEnvName(o.stimKind), M.d0, aqDist2(c, M.q[0], M.q[2]), ti.stimIgnored - M.ti0.stimIgnored);
            {   f32 fa[3], ta; mFeet(c, fa); ta = atan2f(M.q[0] - fa[0], M.q[2] - fa[2]) - mYaw(c);
                while (ta > M_PI_F) ta -= M_TAU_F; while (ta < -M_PI_F) ta += M_TAU_F; ta = fabsf(ta) * 57.29578f;
                if (o.stimKind == ARK_EV_EXPLOSION && aqDist2(c, M.q[0], M.q[2]) >= M.d0 - 40.0f && ta < 35.0f) {   /* no way over there (no path): he holds facing the blast, the glass stays ignored */
                    lg("arkai_m2 prio: he faces the blast (%.0f deg) and keeps ignoring the glass - no path closer", ta); M.prioOk++; mTest(MT_SMOKE); return; } }
            if (o.stimKind == ARK_EV_EXPLOSION && aqDist2(c, M.q[0], M.q[2]) < M.d0 - 40.0f) M.prioOk++;
            else issue("arkai_m2 prio: the explosion did not lure him away from the glass (stimulus %s, %.0f -> %.0f auth)", arkEnvName(o.stimKind), M.d0, aqDist2(c, M.q[0], M.q[2]));
            mTest(MT_SMOKE);
        }
        return; }

    case MT_SMOKE: {   /* #29 smoke, #53 COOLING (+ overlay), #23 the room warning on contact */
        if (M.step == 0) {
            s32 ok = 0;
            if (M.z == 1 && M.tries == 0 && M.ptries == 0 && !M.smokeOk) M.z = 2;   /* Facility first: rooms to hide in after the cloud */
            if ((M.g = mPick(M.z, -1)) < 0) { if (++M.z > 3 && !mRepass("no idle soldier")) mTest(MT_TOGGLE); return; }
            c = aqChr(M.g);
            for (s32 j = 0; j < 8 && !ok; j++) ok = aqPlaceRel(c, (j & 1) ? ((j & 2) ? 0.3f : -0.3f) : 0.0f, 380.0f - 60.0f * (j >> 1)) && arkTacRawSee(c);   /* in front of him, also slightly to either side */
            if (!ok) { mMark(M.g); M.g = -1; if (++M.tries > 20) { M.tries = 0; if (++M.z > 3 && !mRepass("no spot")) mTest(MT_TOGGLE); } return; }
            arkTacTestCalmAll(); arkTacInfo(&M.ti0); M.step = 1; K.t = 0; return;
        }
        if (!aqInfo(M.g, &o)) { lg("arkai_m2 smoke: the soldier died"); mTest(MT_TOGGLE); return; }
        if (M.step == 1) {
            if (o.st != ARK_TAC_COMBAT && !arkTacRawSee(c) && (K.t % 20) == 0) { for (s32 j = 0; j < 4; j++) if (aqPlaceRel(c, 0.0f, 380.0f - 60.0f * j) && arkTacRawSee(c)) break; }   /* he walked on: in front of him again */
            mFeet(c, f); face(f[0], f[1] + 50.0f, f[2]);
            if (o.st == ARK_TAC_COMBAT && o.seeNow) {
                coord3d w; s32 ty = 0;
                for (s32 q = 1; q <= 10 && !ty; q++) if (g_SmokeTypes[q].size >= 60 && g_SmokeTypes[q].duration >= 400) ty = q;
                arkTacInfo(&ti);
                lg("arkai_m2 smoke: soldier 0x%x in combat at %d ticks; alarm waves %d, guards warned %d, rooms covering the way in %d", (u32)(u16)c->chrnum, K.t, ti.radioSent - M.ti0.radioSent, ti.radioRecv - M.ti0.radioRecv, ti.secures - M.ti0.secures);
                if (!ty) { issue("arkai_m2 smoke: no stock smoke type big enough"); mTest(MT_TOGGLE); return; }
                bondAuth(b); mWorld((b[0] + f[0]) / 2, (b[1] + f[1]) / 2 + 30.0f, (b[2] + f[2]) / 2, &w);
                portArkEnvSmoke(&w, ty); M.step = 2; K.t = 0; M.tA = -1; M.cnt0 = o.rounds; arkTacInfo(&M.ti0);
                lg("arkai_m2 smoke: smoke type %d between them", ty);
            } else if (K.t > 10 * TPS) { f32 offD = 0, rng = 0; s32 why = arkTacSeeWhy(c, &offD, &rng); lg("arkai_m2 smoke: no combat in 10 s (state %s, why %d, %.0f deg off, range %.0f, Bond %.0f auth)", arkTacStateName(o.st), why, offD, rng, mDistB(c)); mMark(M.g); M.g = -1; M.step = 0; if (++M.ptries > 6) { issue("arkai_m2 smoke: no soldier to fight"); mTest(MT_TOGGLE); } }
            return;
        }
        if (M.step == 2) {
            if (!o.seeNow && o.st == ARK_TAC_COMBAT && M.tA < 0) M.tA = K.t;
            if (K.t < 3 * TPS) return;
            arkTacInfo(&ti);
            lg("arkai_m2 smoke: sight lost at %d ticks after the smoke, state %s, rounds into the smoke %d (rough), smoke-blind frames %d, rounds fired %d",
               M.tA, arkTacStateName(o.st), o.roundsSmoke, ti.smokeLost - M.ti0.smokeLost, o.rounds - M.cnt0);
            if (M.tA >= 0) M.smokeOk++; else issue("arkai_m2 smoke: the cloud between them did not take his sight");
            if (!mPark(c)) lg("arkai_m2 smoke: Bond parked anyway");
            M.step = 3; K.t = 0; return;
        }
        if (o.st == ARK_TAC_COOL) {
            arkTacInfo(&ti);
            if (!M.coolOk) lg("arkai_m2 smoke: soldier 0x%x gave up the search -> COOLING (yellow) at %d ticks; overlay COOLING rows %d", (u32)(u16)c->chrnum, K.t, ti.hudCoolRows);
            M.coolOk = 1;
            if (ti.hudCoolRows > 0 || K.t > 40 * TPS) { if (!ti.hudCoolRows && arkTacDebugOn()) issue("arkai_m2: the COOLING state never showed in the debug overlay"); mTest(MT_TOGGLE); }
            return;
        }
        if (o.seeNow && (K.t % 60) == 59) { if (!mPark(c)) lg("arkai_m2 smoke: he sees Bond again - parked anyway"); }
        if (M.coolOk) { lg("arkai_m2 smoke: COOLING ended (state %s) at %d ticks", arkTacStateName(o.st), K.t); mTest(MT_TOGGLE); return; }
        if (K.t > 40 * TPS) { issue("arkai_m2 smoke: no COOLING within 40 s after a failed search (state %s)", arkTacStateName(o.st)); mTest(MT_TOGGLE); }
        return; }

    case MT_TOGGLE: {
        if (M.step == 0) { portConsoleRunLine("ark_combat_ai 0"); M.step = 1; K.t = 0; return; }
        if (M.step == 1) {
            if (K.t < 60) return;
            arkTacInfo(&ti);
            {   s32 n0 = arkEnvCount(); coord3d w; w = g_CurrentPlayer->prop->pos; portArkEnvGlass(&w); portArkEnvExplosion(&w, 13);
                lg("arkai_m2: switch 0: %d soldiers in the layer, active %d, env events %d -> %d after a glass + an explosion hook", ti.enrolled, ti.active, n0, arkEnvCount());
                if (ti.enrolled || ti.active || arkEnvCount() != n0) issue("arkai_m2: ark_combat_ai 0 left the layer / the hooks running");
                else M.toggleOk++; }
            portConsoleRunLine("ark_combat_ai 1"); M.step = 2; K.t = 0; return;
        }
        if (K.t < 90) return;
        arkTacInfo(&ti);
        lg("arkai_m2: switch 1: %d soldiers enrolled again", ti.enrolled);
        if (!ti.enrolled) issue("arkai_m2: ark_combat_ai 1 did not enrol the soldiers again");
        portConsoleRunLine("ark_ai_debug 0");
        mTest(MT_END); return; }

    default: break;
    }
    mInputsOff(); arkTacTestQuiet(0);
    arkTacInfo(&ti);
    {   ArkEnvInfo ei; arkEnvInfo(&ei);
        lg("arkai_m2: totals - stimuli step %d quiet %d door %d trace %d impact %d glass %d camera %d radio %d comrade %d body %d loud %d explosion %d, ignored (lower priority) %d",
           ti.stims[ARK_EV_STEP], ti.stims[ARK_EV_QUIET], ti.stims[ARK_EV_DOOR], ti.stims[ARK_EV_TRACE], ti.stims[ARK_EV_IMPACT], ti.stims[ARK_EV_GLASS], ti.stims[ARK_EV_CAMERA],
           ti.stims[ARK_EV_RADIO], ti.stims[ARK_EV_COMRADE], ti.stims[ARK_EV_BODY], ti.stims[ARK_EV_LOUD], ti.stims[ARK_EV_EXPLOSION], ti.stimIgnored);
        lg("arkai_m2: totals - flinches %d, bodies %d, comrade alarms %d, alarm waves %d, warned %d, secures %d, covers %d, COOLING in %d out %d, steps heard %d silent %d, held at glass %d, smoke rounds %d, peripheral caps %d, crouch %d, partial %d, clips %d, hits from hiding %d",
           ti.flinches, ti.bodies, ti.comradeAlarms, ti.radioSent, ti.radioRecv, ti.secures, ti.covers, ti.coolEnter, ti.coolExit, ti.stepsHeard, ti.stepsSilent, ti.roundsHeldGlass, ti.roundsSmoke, ti.periphCapped, ti.crouchSeen, ti.partialCover, ti.extAnims, ti.hitsBlind);
        lg("arkai_m2: totals - 3D lines blocked %d clear %d untraceable %d (floor-line fallback), sense frames %d, rounds fired blind %d, Bond speed max %.2f auth/tick, smoke clouds %d, doors Bond opened %d",
           ti.line3d[0], ti.line3d[1], ti.line3d[2], ti.senseFrames, ti.roundsBlockedFired, ei.bondSpeedMax, ei.smokes, ei.doorOpens);
        lg("arkai_m2: results - elev above %d below %d fail %d | noise ok %d bad %d (zones %x) | hide ok %d bad %d (zones %x, turned %x, cover %x) | body %d glass %d camera %d (real %d) | crouch %d weapon %d partial %d (skip %d) periphery %d bad %d | steps run %d sneak %d bad %d | impact %d | glass line %d (skip %d) | door %d (skip %d) | trace %d | prio %d | smoke %d | cooling %d | toggle %d",
           M.elevOk[0], M.elevOk[1], M.elevFail, M.noiseOk, M.noiseBad, M.noiseZones, M.hidOk, M.hidBad, M.hidZones, M.hidTurn, M.hidCover, M.bodyOk, M.glassOk, M.camOk, M.camReal,
           M.crouchOk, M.weaponOk, M.partialOk, M.partialSkip, M.periphOk, M.periphBad, M.stepRunOk, M.stepSneakOk, M.stepBad, M.impactOk, M.fireLineOk, M.fireLineSkip, M.doorOk, M.doorSkip, M.traceOk, M.prioOk, M.smokeOk, M.coolOk, M.toggleOk); }
    if (MRAN(MT_ELEV) && !M.elevOk[0]) issue("arkai_m2: no soldier ever saw + fought Bond ABOVE him (3D sight)");
    if (MRAN(MT_ELEV) && !M.elevOk[1]) issue("arkai_m2: no soldier ever saw + fought Bond BELOW him (3D sight)");
    if (MRAN(MT_NOISE) && !M.noiseOk) issue("arkai_m2: noise -> approach -> immediate fight never seen");
    if (MRAN(MT_HIDE) && !M.hidOk) issue("arkai_m2: a hit from hiding never ended in a fight with real sight");
    if (MRAN(MT_HIDE) && !M.hidTurn) issue("arkai_m2: a soldier hit from hiding never turned to the shot");
    if (MRAN(MT_HIDE) && !ti.hitsBlind) issue("arkai_m2: no hit from hiding was registered by the layer");
    if (MRAN(MT_BODY) && !M.bodyOk) issue("arkai_m2: no body found");
    if (MRAN(MT_BODY) && !ti.radioSent) issue("arkai_m2: no alarm / warning wave in the whole test");
    if (MRAN(MT_BODY) && !ti.secures) issue("arkai_m2: no soldier in a room nearby ever covered the way in (room-to-room warning)");
    if (MRAN(MT_HIDE) && !ti.covers) issue("arkai_m2: no soldier ever took cover");
    if (MRAN(MT_STEPS) && (!ti.stepsHeard || !ti.stepsSilent)) issue("arkai_m2: steps heard %d / silent %d (both needed)", ti.stepsHeard, ti.stepsSilent);
    if (MRAN(MT_IMPACT) && M.impactRan && !ti.flinches) issue("arkai_m2: no flinch in the whole test");
    if (!(getenv("GE_ARK_M2_ONLY") && getenv("GE_ARK_M2_ONLY")[0]) && !ti.extAnims) issue("arkai_m2: none of the guard clips (flinch / body / radio / look-around) played");
    if (MRAN(MT_SMOKE) && !ti.coolEnter) issue("arkai_m2: COOLING never entered");
    if (ti.roundsBlockedFired) issue("arkai_m2: %d rounds fired without a clear line", ti.roundsBlockedFired);
    finish("arkai_m2 complete");
}
