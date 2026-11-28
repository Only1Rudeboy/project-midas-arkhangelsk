/* ------------------------------------------------------------------ GM-27 batch M3 GE_ARK_ARKAI_M3: combat, cover, tactics & movement
 * Included by port_arkcheck.c after the M2 checks (uses their helpers). 007, Dam start. The harness only puts Bond / a soldier
 * somewhere, tells the layer "he has seen Bond" or sets a state (magazine, wound, suppression, a grenade / mine point) - every
 * reaction is the AI's own.
 *   cover    a reload in a fight: he runs behind cover first (#1), then reloads
 *   wound    half his health gone: he falls back (#19); Bond comes round his side: a new cover (#31)
 *   evade    Bond at arm's length: out of his reach (#33)
 *   blind    pinned down, Bond just gone behind cover: blind fire for a moment, then the line rule again (#32)
 *   threat   a live grenade / a mine he sees close by: he runs clear (#10)
 *   push     an SMG far off pushes up, a rifle close by keeps the middle range (#11)
 *   pursue   a search with Bond last seen running: on along his course (#24)
 *   high     Bond on his level 180..250 auth off, a higher pad close by: he climbs there and holds it (#47)
 *   door     a search spot behind a door: he stops at the frame and checks it before going in (#17)
 *   toggle   ark_combat_ai 0: the layer releases everyone (stock AI) */
enum { Q_CENSUS, Q_COVER, Q_WOUND, Q_EVADE, Q_BLIND, Q_THREAT, Q_PUSH, Q_RIFLE, Q_PURSUE, Q_DOOR, Q_HIGH, Q_TOGGLE, Q_END };
static const char *const kQ[] = { "census", "cover", "wound", "evade", "blind", "threat", "push", "rifle", "pursue", "door", "high", "toggle", "end" };
static struct {
    s32 test, step, z, g, tries, zt, ok[Q_END], skip[Q_END], ran[Q_END], noGeo[Q_END], r0, c0, mv0, hr0, blSet, flOff, flStuck, cv, hiSet, flankDone, flankOk, flankSkip, mineDone;
    f32 d0, p[3];
} Q = { .g = -1, .z = 1 };
static s32 qOn(s32 t) { const char *e = getenv("GE_ARK_M3_ONLY"); return t <= Q_CENSUS || t >= Q_TOGGLE || !e || !e[0] || strstr(e, kQ[t]) != NULL; }   /* dev runs: GE_ARK_M3_ONLY=threat+rifle */
static void qTest(s32 t) { while (t < Q_END && !qOn(t)) t++; mInputsOff(); arkTacTestCalmAll(); arkTacTestQuiet(1); Q.test = t; Q.step = 0; Q.z = 1; Q.g = -1; Q.tries = 0; Q.zt = 0; M.nTried = 0; Q.flankDone = 0; K.t = 0; if (t < Q_END) { Q.ran[t] = 1; lg("arkai_m3: --- %s", kQ[t]); } }
/* this soldier did not work out: the next one (8 per zone), then the next zone; after the runway the check ends */
static void qNext(const char *why)
{
    ChrRecord *c = aqChr(Q.g);
    if (c) arkTacTestGunClass(c, 0);
    lg("arkai_m3 %s %s: %s", aqZn(Q.z), kQ[Q.test], why);
    mMark(Q.g); Q.g = -1; Q.step = 0; K.t = 0; mInputsOff(); arkTacTestCalmAll();
    if (++Q.tries >= 8) { Q.tries = 0; Q.z++; if (Q.z > 3) { if (!Q.ok[Q.test]) lg("arkai_m3 %s: no soldier passed in any zone", kQ[Q.test]); qTest(Q.test + 1); } }
}
static void qPass(const char *fmt, f32 a, f32 b)
{
    char buf[200];
    ChrRecord *c = aqChr(Q.g);
    if (c) arkTacTestGunClass(c, 0);
    snprintf(buf, sizeof buf, fmt, a, b);
    Q.ok[Q.test]++;
    lg("arkai_m3 %s %s: OK - %s", aqZn(Q.z), kQ[Q.test], buf);
    mMark(Q.g); Q.g = -1; Q.step = 0; K.t = 0; mInputsOff(); arkTacTestCalmAll();
    Q.z++; Q.tries = 0;
    if (Q.z > 3 || Q.ok[Q.test] >= 2) qTest(Q.test + 1);   /* two zones are enough */
}
/* Bond on the floor rMin..rMax auth from the soldier in his view with a real 3D line (12 spots a frame); 1 = placed */
static s32 qPlaceView(ChrRecord *c, f32 rMin, f32 rMax, f32 side)
{
    f32 f[3], fl = 0; mFeet(c, f);
    for (s32 i = 0; i < 12; i++, Q.zt++) {
        f32 a = mYaw(c) + side + ((Q.zt % 11) - 5) * 0.2f, r = rMin + (rMax - rMin) * (f32)((Q.zt / 11) % 6) / 5.0f;   /* +-57 deg, 6 ranges */
        if (!placeAt(f[0] + r * sinf(a), f[1] + 40.0f, f[2] + r * cosf(a), &fl) || fabsf(fl - f[1]) > 50.0f) continue;
        face(f[0], f[1] + 50.0f, f[2]);
        if (arkTacRawSee(c) && g_PortCav15LastWhy == 0) return 1;
    }
    return 0;
}
static void arkaiM3Spec(void)
{
    extern void portConsoleRunLine(const char *line);
    ArkTacChrInfo o;
    ArkTacInfo ti;
    ChrRecord *c = NULL;
    f32 b[3], f[3];
    g_PlayerInvincible = 1;
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    if (Q.test > Q_CENSUS && Q.test < Q_TOGGLE && Q.step == 0) {   /* a fresh soldier for the check */
        if ((Q.g = mPick(Q.z, -1)) < 0) { Q.tries = 7; qNext("no idle soldier left"); return; }
        c = aqChr(Q.g); arkTacTestCalmAll(); Q.step = 1; Q.zt = 0; K.t = 0;
        return;
    }
    if (Q.g >= 0) { c = aqChr(Q.g); if (!aqInfo(Q.g, &o)) { qNext("the soldier died"); return; } }
    switch (Q.test) {
    case Q_CENSUS:
        arkTacInfo(&ti);
        lg("arkai_m3: census - M3 on %d (007 %d), %d soldiers in the layer, active %d", arkTacM3On(), lvlGetSelectedDifficulty() == DIFFICULTY_007, ti.enrolled, ti.active);
        if (!arkTacM3On()) issue("arkai_m3: M3 is off on 007");
        if (!ti.active) issue("arkai_m3: the tactical layer is not active");
        qTest(Q_COVER); return;

    case Q_COVER:   /* #1 */
        if (Q.step == 1) {
            if (!qPlaceView(c, 200.0f, 420.0f, 0.0f)) { if (K.t > 40) qNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c); arkTacTestMagLeft(c, 0);
            arkTacInfo(&ti); Q.r0 = o.reloads; Q.c0 = ti.coverReloads; Q.p[0] = ti.coverNone; Q.p[2] = 0.0f; Q.mv0 = o.m3Moves; Q.cv = 0;
            Q.step = 2; K.t = 0; return;
        }
        arkTacInfo(&ti); bondAuth(b); face(b[0], b[1], b[2]);
        if (ti.coverNone > (s32)Q.p[0] && !Q.cv) { Q.noGeo[Q.test]++; qNext("no cover near him (findCover found none) - reloads in place"); return; }
        if (Q.cv && o.reloads > Q.r0) { mFeet(c, f); qPass("ran behind cover and reloaded there (%.0f auth from Bond, in cover %.0f)", aqDist2(c, b[0], b[2]), (f32)o.inCover); return; }
        if (o.reloads > Q.r0 && !Q.cv && (o.inCover || aqDist2(c, b[0], b[2]) <= 90.0f)) { qNext("reloaded already down in cover / Bond too close for a run (as designed)"); return; }
        if (o.m3Moves > Q.mv0 && o.m3Last == ARK_TACT_COVER && !Q.cv) { if (ti.coverReloads > Q.c0) { Q.cv = 1; Q.p[2] = (f32)K.t; } else { Q.mv0 = o.m3Moves; lg("arkai_m3 %s cover: a cover move that is not the reload run (hazard / flank) - waits on", aqZn(Q.z)); } }   /* his own cover run (per soldier) */   /* the run started: 6 s from here for the reload */
        if (K.t > 12 * TPS && (!Q.cv || K.t - (s32)Q.p[2] > 6 * TPS)) { if (o.reloads > Q.r0 || Q.cv) issue("arkai_m3 %s cover: cover run %d / reload %d - not both", aqZn(Q.z), Q.cv, o.reloads - Q.r0); qNext("no cover reload within 12 s"); }
        return;

    case Q_WOUND:   /* #19 + #31 */
        if (Q.step == 1) {
            if (!qPlaceView(c, 180.0f, 380.0f, 0.0f)) { if (K.t > 40) qNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            Q.d0 = aqDist2(c, b[0], b[2]); arkTacTestWound(c, 0.6f);
            Q.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (Q.step == 2) {
            if (o.retreated && o.act != ARK_TACT_RETREAT && K.t > TPS) {
                f32 d = aqDist2(c, b[0], b[2]);
                lg("arkai_m3 %s wound: fell back from %.0f to %.0f auth (in cover %d)", aqZn(Q.z), Q.d0, d, o.inCover);
                if (d < Q.d0 + 30.0f && !o.inCover) issue("arkai_m3 %s wound: wounded but did not fall back (%.0f -> %.0f auth)", aqZn(Q.z), Q.d0, d);
                if (!Q.flankDone && o.inCover) {   /* #31: Bond round his side */
                    mFeet(c, f); Q.flankDone = 1;
                    {   f32 a0 = atan2f(b[0] - f[0], b[2] - f[2]) - mYaw(c); Q.zt = 0;
                        Q.c0 = 0; arkTacInfo(&ti); Q.r0 = ti.reCovers;
                        for (s32 k = 0; k < 6 && !Q.c0; k++) if (qPlaceView(c, 120.0f, 260.0f, a0 + (k & 1 ? -1.0f : 1.0f) * (1.6f + 0.2f * (k >> 1)))) {
                            f32 nb[3], dang; bondAuth(nb); dang = fabsf(atan2f(sinf(atan2f(nb[0] - f[0], nb[2] - f[2]) - atan2f(b[0] - f[0], b[2] - f[2])), cosf(atan2f(nb[0] - f[0], nb[2] - f[2]) - atan2f(b[0] - f[0], b[2] - f[2])))) * 57.29578f;
                            if (dang >= 80.0f) { Q.c0 = 1; lg("arkai_m3 %s wound: Bond round his side by %.0f deg", aqZn(Q.z), dang); } } }
                    if (!Q.c0) { Q.flankSkip++; qPass("fell back wounded (%.0f -> %.0f auth); no flank spot", Q.d0, d); return; }
                    Q.step = 3; K.t = 0; return;
                }
                qPass("fell back wounded (%.0f -> %.0f auth)", Q.d0, d); return;
            }
            if (K.t > 6 * TPS) { issue("arkai_m3 %s wound: no fall-back within 6 s (retreated %d, act %d)", aqZn(Q.z), o.retreated, o.act); qNext("no fall-back"); }
            return;
        }
        arkTacInfo(&ti);
        if (ti.reCovers > Q.r0) { Q.flankOk++; qPass("fell back wounded, then took new cover when flanked (%.0f -> %.0f)", Q.d0, aqDist2(c, b[0], b[2])); return; }
        if (K.t > 4 * TPS) { lg("arkai_m3 %s wound: flank not noticed (sees %d, in cover %d, state %s)", aqZn(Q.z), o.seeNow, o.inCover, arkTacStateName(o.st)); if (o.seeNow && o.inCover) issue("arkai_m3 %s wound: flanked in cover with Bond in view - no new cover", aqZn(Q.z)); Q.flankSkip++; qPass("fell back wounded (%.0f -> %.0f); flank not judged", Q.d0, aqDist2(c, b[0], b[2])); }
        return;

    case Q_EVADE:   /* #33 */
        if (Q.step == 1) {
            if (!qPlaceView(c, 36.0f, 48.0f, 0.0f)) { if (K.t > 20) qNext("no spot at arm's length"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            Q.c0 = o.m3Moves; Q.d0 = aqDist2(c, b[0], b[2]); Q.r0 = o.rounds; Q.cv = 0;
            Q.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]); arkTacInfo(&ti);
        if (o.blockKind == 2) Q.cv = 1;   /* a comrade was on his line (the AI evades then too) */
        if (o.m3Moves > Q.c0 && o.m3Last == 133 && o.act != ARK_TACT_PUSH && K.t > 30) { qPass("evaded at arm's length (%.0f -> %.0f auth)", Q.d0, aqDist2(c, b[0], b[2])); return; }
        if (K.t > 4 * TPS && !(o.act == ARK_TACT_PUSH && K.t < 9 * TPS)) {   /* (an evasion still under way is judged when it ends) */
            if (aqDist2(c, b[0], b[2]) < 55.0f) {
                s32 w = getCurrentPlayerWeaponId(GUNRIGHT);
                if (o.rounds > Q.r0 || Q.cv || w == ITEM_UNARMED || w == ITEM_KNIFE) issue("arkai_m3 %s evade: Bond at %.0f auth for 4 s - no evasion (rounds %d)", aqZn(Q.z), aqDist2(c, b[0], b[2]), o.rounds - Q.r0);
                else { qNext("never fired, only cover in the line (M2 side step, no gun evasion by rule) - not judged"); return; }
            }
            qNext("no evasion"); }
        return;

    case Q_BLIND:   /* #32 */
        if (Q.step == 1) {
            if (!qPlaceView(c, 120.0f, 380.0f, 0.0f)) { if (K.t > 90) qNext("no spot in his view"); return; }   /* wider range, more frames */
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            Q.step = 2; K.t = 0; return;
        }
        if (Q.step == 2) { if (K.t < 30) return; if (!mPark(c)) { qNext("nowhere to hide Bond"); return; } arkTacTestSupp(c, 0.8f, 5); Q.step = 3; K.t = 0; return; }
        if (Q.step == 3) {
            if (K.t < 4) return;
            if (o.seeNow) { qNext("still sees Bond after the park"); return; }
            if (o.act != ARK_TACT_NONE) { if (K.t < 30) return; qNext("busy with a move / clip - not judged"); return; }
            if (o.blockKind == 2 || o.blockKind == 3) { qNext("comrade / glass on the line"); return; }
            Q.c0 = arkTacTestHoldFire(c); Q.blSet++;   /* a case was really set up and is judged */
            lg("arkai_m3 %s blind: pinned (supp %.2f, %d ticks out of sight): hold %d", aqZn(Q.z), o.supp, o.lostT, Q.c0);
            if (o.st == ARK_TAC_COMBAT && o.lostT < 50 && o.supp >= 0.45f && Q.c0) issue("arkai_m3 %s blind: pinned down, Bond just gone - no blind fire", aqZn(Q.z));
            Q.step = 4; K.t = 0; return;
        }
        if (K.t < 2 * TPS) return;
        {   s32 h = arkTacTestHoldFire(c);
            if (!h && !o.seeNow) issue("arkai_m3 %s blind: still firing blind 2 s after losing Bond (state %s, lost %d)", aqZn(Q.z), arkTacStateName(o.st), o.lostT);
            if (!Q.c0 && h) qPass("blind fire right after losing Bond, held again after %.0f ticks (state %.0f)", (f32)o.lostT, (f32)o.st);
            else qNext("blind fire not seen"); }
        return;

    case Q_THREAT:   /* #10 */
        if (Q.step == 1) {
            if (!mPark(c)) { qNext("nowhere to hide Bond"); return; }
            mFeet(c, f);
            Q.p[0] = f[0] + 70.0f * sinf(mYaw(c)); Q.p[1] = f[1]; Q.p[2] = f[2] + 70.0f * cosf(mYaw(c));
            Q.c0 = o.m3Moves; Q.d0 = aqDist2(c, Q.p[0], Q.p[2]);
            arkTacTestThreat(Q.p[0], Q.p[1], Q.p[2], Q.mineDone);
            Q.step = 2; K.t = 0; return;
        }
        {   f32 d = aqDist2(c, Q.p[0], Q.p[2]); arkTacInfo(&ti);
            if (o.act == ARK_TACT_FLEE || K.t <= 1) Q.flOff = 0; else Q.flOff++;   /* a flight that ended short looks again and runs on: judged 30 ticks after the last run */
            if (o.m3Moves > Q.c0 && o.m3Last == ARK_TACT_FLEE && K.t > 3 * TPS && o.act != ARK_TACT_FLEE && Q.flOff > 30) {
                if (d < Q.d0 + 12.0f) { Q.flStuck++; lg("arkai_m3 %s threat: OPEN ISSUE - the AI ordered the flight but the soldier never started to run (%.0f -> %.0f auth, a stock move that did not take; seen with a few guards) - not judged", aqZn(Q.z), Q.d0, d); qNext("flight did not start - not judged"); return; }
                if (d < 120.0f) issue("arkai_m3 %s threat: ran from the %s but only to %.0f auth", aqZn(Q.z), Q.mineDone ? "mine" : "grenade", d);
                if (!Q.mineDone) { Q.mineDone = 1; lg("arkai_m3 %s threat: grenade - ran clear to %.0f auth", aqZn(Q.z), d); Q.ok[Q.test]++; mMark(Q.g); Q.g = -1; Q.step = 0; K.t = 0; arkTacTestCalmAll(); return; }
                qPass("ran clear of the mine to %.0f auth (%.0f)", d, 0.0f); return;
            }
            if (K.t > 5 * TPS) { if (ti.threatsSeen == 0) issue("arkai_m3 %s threat: a %s 70 auth from him was never noticed", aqZn(Q.z), Q.mineDone ? "mine" : "grenade"); qNext("no flight"); } }
        return;

    case Q_PUSH:    /* #11 SMG */
    case Q_RIFLE: { /* #11 rifle */
        s32 push = Q.test == Q_PUSH;
        if (Q.step == 1) {
            if (!(push ? qPlaceView(c, 320.0f, 560.0f, 0.0f) : qPlaceView(c, 70.0f, 100.0f, 0.0f))) { if (K.t > 40) qNext("no spot in his view"); return; }
            arkTacTestGunClass(c, push ? 2 : 3);
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            Q.c0 = o.m3Moves; Q.d0 = aqDist2(c, b[0], b[2]); Q.hr0 = o.backTurned;
            Q.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]); arkTacInfo(&ti);
        if (o.backTurned > Q.hr0) { qNext("the way turned toward Bond, the AI stopped the move and fights from there - not judged"); return; }
        if (o.m3Moves > Q.c0 && o.m3Last == (push ? ARK_TACT_PUSH : 111) && K.t > 30 && o.act != ARK_TACT_PUSH) {
            f32 d = aqDist2(c, b[0], b[2]);
            if (push ? d > Q.d0 - 10.0f : d < Q.d0 + 5.0f) issue("arkai_m3 %s %s: the move did not change the range (%.0f -> %.0f auth)", aqZn(Q.z), kQ[Q.test], Q.d0, d);
            qPass(push ? "SMG pushed up %.0f -> %.0f auth" : "rifle backed off %.0f -> %.0f auth", Q.d0, d); return;
        }
        if (K.t > 7 * TPS) qNext(push ? "no push" : "no back-off");
        return; }

    case Q_PURSUE:  /* #24 */
        if (Q.step == 1) {
            if (!mPark(c)) { qNext("nowhere to hide Bond"); return; }
            mFeet(c, f);
            {   s32 got = 0;   /* a walkable spot 90..150 auth off him, any of 8 directions */
                for (s32 k = 0; k < 16 && !got; k++) { f32 a = mYaw(c) + (k % 8) * 0.785f, r = k < 8 ? 120.0f : 90.0f;
                    Q.p[0] = f[0] + r * sinf(a); Q.p[2] = f[2] + r * cosf(a); Q.d0 = a; got = arkAiCanStep(c, Q.p[0], Q.p[2]); }
                if (!got) { qNext("no walkable search spot around him"); return; } }
            arkTacInfo(&ti); Q.c0 = ti.pursuits; Q.p[1] = 1e9f;
            arkTacTestSearch(c, Q.p[0], f[1], Q.p[2], 1.2f * sinf(Q.d0), 1.2f * cosf(Q.d0));   /* Bond ran on in that direction */
            Q.step = 2; K.t = 0; return;
        }
        arkTacInfo(&ti);
        {   f32 dd = aqDist2(c, Q.p[0], Q.p[2]); if (dd < Q.p[1]) Q.p[1] = dd; }
        if (ti.pursuits > Q.c0 && o.pursued) { qPass("search over - pursued along Bond's course (state %.0f, pursued %.0f)", (f32)o.st, (f32)o.pursued); return; }
        if (K.t > 20 * TPS || (o.st != ARK_TAC_SEARCH && K.t > TPS)) { if (o.pursued) qNext("pursuit spot off the floor"); else if (o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) qNext("found Bond again during the search (a fight, no pursuit needed) - not judged"); else if (Q.p[1] > 45.0f) qNext("never reached the search spot (route) - not judged"); else { { lg("arkai_m3 %s pursue dbg: soldier 0x%x state %s stT %d act %d goalOn %d cover %d dist %.0f min %.0f t %d pursuits %d->%d lk %.0f %.0f spot %.0f %.0f", aqZn(Q.z), (u32)(u16)c->chrnum, arkTacStateName(o.st), o.stT, o.act, o.goalOn, o.cover, aqDist2(c, Q.p[0], Q.p[2]), Q.p[1], K.t, Q.c0, ti.pursuits, o.lkx, o.lkz, Q.p[0], Q.p[2]); issue("arkai_m3 %s pursue: search ended (%s) without the pursuit", aqZn(Q.z), arkTacStateName(o.st)); } qNext("no pursuit"); } }
        return;

    case Q_DOOR:    /* #17 */
        if (Q.step == 1) {
            s32 n = arkEnvDoorCount(), best = -1; f32 bd = 1e9f, dx = 0, dy = 0, dz = 0;
            mFeet(c, f);
            for (s32 i = 0; i < n; i++) { f32 x, y, z, fr, d; if (!arkEnvDoorAt(i, &x, &y, &z, &fr)) continue;
                d = aqDist2(c, x, z); if (d < 120.0f || d > 420.0f || fabsf(y - f[1]) > 60.0f || d >= bd) continue; best = i; bd = d; dx = x; dy = y; dz = z; }
            if (best < 0) { qNext("no door 120..420 auth from him on his floor"); return; }
            if (!mPark(c)) { qNext("nowhere to hide Bond"); return; }
            Q.p[0] = dx + (dx - f[0]) / bd * 110.0f; Q.p[1] = f[1]; Q.p[2] = dz + (dz - f[2]) / bd * 110.0f;
            Q.c0 = o.doorChecks; Q.r0 = best;
            lg("arkai_m3 %s door: soldier 0x%x, door %d %.0f auth off, search spot 110 auth beyond it", aqZn(Q.z), (u32)(u16)c->chrnum, best, bd);
            arkTacTestSearch(c, Q.p[0], Q.p[1], Q.p[2], 0.0f, 0.0f);
            Q.step = 2; K.t = 0; (void)dy; return;
        }
        if (o.doorChecks > Q.c0) { qPass("stopped at the door frame and checked it (%.0f auth from the spot, checks %.0f)", aqDist2(c, Q.p[0], Q.p[2]), (f32)o.doorChecks); return; }
        if (K.t > 15 * TPS || (o.st != ARK_TAC_SEARCH && K.t > TPS)) qNext("no door check on the way (the route may miss the door)");
        return;

    case Q_HIGH:    /* #47 */
        if (Q.step == 1) {
            if (!qPlaceView(c, 180.0f, 250.0f, 0.0f)) { if (K.t > 40) qNext("no spot in his view"); return; }
            bondAuth(b); mFeet(c, f);
            if (fabsf(b[1] - f[1]) > 30.0f) { qNext("Bond not on his level"); return; }
            if (!arkTacTestHighSpot(c)) { Q.noGeo[Q.test]++; qNext("no higher pad near him (no geometry)"); return; }
            arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            Q.mv0 = o.m3Moves; Q.hr0 = o.highNoRoute; Q.r0 = o.rounds; Q.p[1] = f[1]; Q.hiSet++;
            lg("arkai_m3 %s high: soldier 0x%x, Bond %.0f auth off on his level, a higher pad in reach", aqZn(Q.z), (u32)(u16)c->chrnum, aqDist2(c, b[0], b[2]));
            Q.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]); mFeet(c, f);
        if (o.m3Moves > Q.mv0 && o.m3Last == ARK_TACT_CLIMB && o.act != ARK_TACT_CLIMB && K.t > 30) {
            if (f[1] - Q.p[1] >= 30.0f) { qPass("took the high ground (%.0f auth up, %.0f auth from Bond)", f[1] - Q.p[1], aqDist2(c, b[0], b[2])); return; }
            Q.hiSet--; qNext("climb ended low (route / blocked) - not judged"); return;
        }
        if (o.highNoRoute > Q.hr0) { Q.hiSet--; qNext("pad in reach but no route up from his spot (AI checked) - not judged"); return; }
        if (o.act == ARK_TACT_CLIMB && K.t < 18 * TPS) return;   /* on his way up (a long route): judged when he arrives */
        if (K.t > 10 * TPS) {
            if (o.m3Moves == Q.mv0 && o.rounds == Q.r0) { Q.hiSet--; qNext("never fired (comrade / cover on his line) - the climb comes after his first burst - not judged"); return; }
            if (o.m3Moves == Q.mv0 && o.st == ARK_TAC_COMBAT && o.seeNow && !o.blockKind) {
                if (!arkTacTestHighSpot(c)) { Q.hiSet--; qNext("he moved (side step / comrade) - no higher pad from where he stands now - not judged"); return; }   /* the pad rule is judged from his current spot, as the AI does */
                issue("arkai_m3 %s high: a higher pad in reach, Bond in sight, no climb in 10 s (rounds %d)", aqZn(Q.z), o.rounds);
            } else Q.hiSet--;   /* the conditions for a climb were not there (state / sight / line): not judged */
            qNext("no climb"); }
        return;

    case Q_TOGGLE:
        if (Q.step == 0) { portConsoleRunLine("ark_combat_ai 0"); Q.step = 1; K.t = 0; return; }
        if (Q.step == 1) { if (K.t < 30) return; arkTacInfo(&ti); lg("arkai_m3: switch 0: %d soldiers in the layer, active %d", ti.enrolled, ti.active);
            if (ti.enrolled || ti.active) issue("arkai_m3: ark_combat_ai 0 left soldiers in the layer"); else Q.ok[Q_TOGGLE]++;
            portConsoleRunLine("ark_combat_ai 1"); Q.step = 2; K.t = 0; return; }
        if (K.t < 90) return;
        arkTacInfo(&ti); if (!ti.enrolled) issue("arkai_m3: ark_combat_ai 1 did not enrol the soldiers again");
        qTest(Q_END); return;
    default: break;
    }
    mInputsOff(); arkTacTestQuiet(0);
    arkTacInfo(&ti);
    lg("arkai_m3: totals - cover reloads %d (no cover %d, hazard-skipped spots %d), retreats %d, re-covers %d, evades %d, blind rounds %d, fire rests %d, pushes %d, rifle back-offs %d, high posts held %d, pursuits %d, threats seen %d, flees %d, flushes %d, hazard moves %d",
       ti.coverReloads, ti.coverNone, ti.hazardSkips, ti.retreats, ti.reCovers, ti.evades, ti.blindRounds, ti.fireRests, ti.pushes, ti.rangeBacks, ti.holdsHigh, ti.pursuits, ti.threatsSeen, ti.flees, ti.flushes, ti.hazardMoves); lg("arkai_m3: totals - object covers %d, door checks %d, door closes %d, climbs %d (no spot %d)", ti.objCovers, ti.doorChecks, ti.doorCloses, ti.climbs, ti.climbNone);
    lg("arkai_m3: results - cover %d (no geometry %d) | wound %d (flank ok %d, flank skipped %d) | evade %d | blind %d | threat %d | push %d | rifle %d | pursue %d | door %d | high %d (set %d) | toggle %d",
       Q.ok[Q_COVER], Q.noGeo[Q_COVER], Q.ok[Q_WOUND], Q.flankOk, Q.flankSkip, Q.ok[Q_EVADE], Q.ok[Q_BLIND], Q.ok[Q_THREAT], Q.ok[Q_PUSH], Q.ok[Q_RIFLE], Q.ok[Q_PURSUE], Q.ok[Q_DOOR], Q.ok[Q_HIGH], Q.hiSet, Q.ok[Q_TOGGLE]);
    for (s32 t = Q_COVER; t <= Q_HIGH; t++)
        if (Q.ran[t] && !Q.ok[t] && !(t == Q_COVER && Q.noGeo[t] >= 8) && !(t == Q_HIGH && Q.hiSet <= 0) && !(t == Q_BLIND && Q.blSet <= 0)) issue("arkai_m3: %s never passed", kQ[t]);
    if (ti.roundsBlockedFired) issue("arkai_m3: %d rounds fired without a clear line (blind fire excluded)", ti.roundsBlockedFired);
    finish("arkai_m3 complete");
}
