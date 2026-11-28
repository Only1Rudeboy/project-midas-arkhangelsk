/* ------------------------------------------------------------------ GM-27 batch M4 GE_ARK_ARKAI_M4: squad tactics, roles, alarms & routines
 * Included by port_arkcheck.c after the M3 checks (uses their helpers). 007, Dam start. The harness puts Bond / a soldier
 * somewhere, tells the layer "he has seen Bond", empties a magazine or lets a gun drop - every reaction is the AI's own.
 *   roles    one officer per zone with soldiers (#6 #14)
 *   cover    a fighter reloads, a comrade with a free line covers him (#38)
 *   flank    two fighters: while one keeps Bond busy, the other runs round Bond's side (#2)
 *   mark     a rifle at range who sees Bond radios his spot to a searching comrade (#42)
 *   backup   a lone fighter radios for backup - calm guards move up to the last known spot (#40)
 *   officer  the officer falls: chaos for a while, then the next man takes command (#14)
 *   pickup   a fighter loses his gun - he runs to it and picks it up (#51)
 *   aim      his aim settles while he keeps Bond in view
 *   alarm    an alarm box near a fighter, away from Bond: he sprints to it and sounds it (#9; not judged without a box)
 *   relay    a fruitless search hands the next area to a calm comrade (#39)
 *   witness  a scientist who sees Bond shouts for the guards and runs (#41; not judged without a scientist)
 *   idle     calm guards pause / look round on their own, chat when two stand close (#12 #50 #49) */
enum { R_ROLES, R_COVER, R_FLANK, R_MARK, R_BACKUP, R_OFFICER, R_PICKUP, R_AIM, R_ALARM, R_RELAY, R_WITNESS, R_IDLE, R_END };
static const char *const kR[] = { "roles", "cover", "flank", "mark", "backup", "officer", "pickup", "aim", "alarm", "relay", "witness", "idle", "end" };
static struct {
    s32 test, step, z, g, g2, tries, ok[R_END], ran[R_END], notJudged[R_END], c0, c1, c2, saw, old;
    f32 a0, p[3];
    ArkTacInfo t0;
} R4 = { .g = -1, .g2 = -1, .z = 1 };
static s32 rOn(s32 t) { const char *e = getenv("GE_ARK_M4_ONLY"); return t <= R_ROLES || !e || !e[0] || strstr(e, kR[t]) != NULL; }
static void rTest(s32 t)
{
    while (t < R_END && !rOn(t)) t++;
    mInputsOff(); arkTacTestCalmAll(); arkTacTestIdle(0); arkTacTestQuiet(t == R_COVER || t == R_PICKUP || t == R_AIM);   /* the squad checks need the radio */
    R4.test = t; R4.step = 0; R4.z = 1; R4.g = R4.g2 = -1; R4.tries = 0; M.nTried = 0; K.t = 0; Q.zt = 0;
    if (t < R_END) { R4.ran[t] = 1; lg("arkai_m4: --- %s", kR[t]); }
}
static void rDone(void) { ChrRecord *c = aqChr(R4.g); if (c) arkTacTestGunClass(c, 0); mMark(R4.g); mMark(R4.g2); R4.g = R4.g2 = -1; R4.step = 0; K.t = 0; mInputsOff(); arkTacTestCalmAll(); }
static void rNext(const char *why)
{
    lg("arkai_m4 %s %s: %s", aqZn(R4.z), kR[R4.test], why);
    rDone();
    if (++R4.tries >= 6) { R4.tries = 0; R4.z++; if (R4.z > 3) { if (!R4.ok[R4.test]) lg("arkai_m4 %s: no case passed in any zone", kR[R4.test]); rTest(R4.test + 1); } }
}
static void rSkip(const char *why) { R4.notJudged[R4.test]++; rNext(why); }
static void rPass(const char *fmt, f32 a, f32 b)
{
    char buf[200];
    snprintf(buf, sizeof buf, fmt, a, b);
    R4.ok[R4.test]++;
    lg("arkai_m4 %s %s: OK - %s", aqZn(R4.z), kR[R4.test], buf);
    rDone(); rTest(R4.test + 1);   /* one zone is enough */
}
/* an idle comrade of c in his zone within maxD (on his floor) */
static s32 rMate(ChrRecord *c, s32 ex, f32 minD, f32 maxD)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    ArkTacChrInfo oc; f32 f[3];
    if (!arkTacChrInfo(c, &oc)) return -1;
    mFeet(c, f);
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *o = &g_ChrSlots[i]; ArkTacChrInfo oi; f32 d;
        if (o == c || i == ex || mWasTried(i) || !aqAlive(o) || !arkTacChrInfo(o, &oi) || oi.zone != oc.zone || oi.st != ARK_TAC_IDLE) continue;
        if (o->actiontype == ACT_ANIM || !mOnFloor(o)) continue;
        d = aqDist2(o, f[0], f[2]);
        if (d >= minD && d <= maxD && fabsf(o->prop->pos.y / SC() - 22.0f - f[1]) < 120.0f) return i;
    }
    return -1;
}
static s32 rCountCalmNear(ChrRecord *c, f32 r0, f32 r1)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    ArkTacChrInfo oc; f32 f[3]; s32 n = 0;
    if (!arkTacChrInfo(c, &oc)) return 0;
    mFeet(c, f);
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *o = &g_ChrSlots[i]; ArkTacChrInfo oi; f32 d;
        if (o == c || !aqAlive(o) || !arkTacChrInfo(o, &oi) || oi.zone != oc.zone) continue;
        if (!(oi.st == ARK_TAC_IDLE || oi.st == ARK_TAC_COOL || oi.st == ARK_TAC_SECURE || oi.st == ARK_TAC_SUSP)) continue;
        d = aqDist2(o, f[0], f[2]);
        if (d >= r0 && d <= r1 && fabsf(o->prop->pos.y / SC() - 22.0f - f[1]) < 300.0f) n++;
    }
    return n;
}
static f32 rBear(ChrRecord *c, f32 x, f32 z) { return atan2f(c->prop->pos.x / SC() - x, c->prop->pos.z / SC() - z); }
static void arkaiM4Spec(void)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    ArkTacChrInfo o, o2;
    ArkTacInfo ti;
    ChrRecord *c = NULL, *c2 = NULL;
    f32 b[3];
    g_PlayerInvincible = 1;
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    if (R4.test > R_ROLES && R4.test < R_IDLE && R4.test != R_WITNESS && R4.step == 0) {   /* a fresh soldier */
        if ((R4.g = mPick(R4.z, -1)) < 0) { R4.tries = 5; rNext("no idle soldier left"); return; }
        arkTacTestCalmAll(); R4.step = 1; K.t = 0; Q.zt = 0;
        return;
    }
    if (R4.g >= 0 && R4.test != R_WITNESS) { c = aqChr(R4.g); if (!aqInfo(R4.g, &o)) { if (R4.test != R_OFFICER || R4.step < 3) { rNext("the soldier died"); return; } } }
    if (R4.g2 >= 0) { c2 = aqChr(R4.g2); if (!aqInfo(R4.g2, &o2)) { rNext("the comrade died"); return; } }
    arkTacInfo(&ti);
    switch (R4.test) {
    case R_ROLES:
        if (K.t < 3 * TPS) return;
        lg("arkai_m4: census - M4 on %d, %d soldiers in the layer, officers %d (dam %d facility %d runway %d), elites %d", arkTacM4On(), ti.enrolled, ti.officers, arkTacTestLeader(1), arkTacTestLeader(2), arkTacTestLeader(3), ti.elites);
        if (!arkTacM4On()) issue("arkai_m4: M4 is off on 007");
        if (ti.enrolled && ti.officers < 1) issue("arkai_m4: soldiers in the layer but no officer");
        if (arkTacTestLeader(1) < 0) { s32 n = 0; for (s32 i = 0; i < g_NumChrSlots; i++) { ArkTacChrInfo oi; if (aqAlive(&g_ChrSlots[i]) && arkTacChrInfo(&g_ChrSlots[i], &oi) && oi.zone == 1) n++; } if (n) issue("arkai_m4: %d dam soldiers, no dam officer", n); }
        else { ArkTacChrInfo oi; if (aqInfo(arkTacTestLeader(1), &oi) && oi.role != ARK_ROLE_OFFICER) issue("arkai_m4: the dam officer does not have the officer role"); }
        R4.ok[R_ROLES]++; rTest(R_COVER); return;

    case R_COVER:   /* #38 */
        if (R4.step == 1) {
            if ((R4.g2 = rMate(c, -1, 40.0f, 450.0f)) < 0) { rSkip("no comrade within 450 auth - not judged"); return; }
            R4.step = 2; K.t = 0; return;
        }
        if (R4.step == 2) {
            c2 = aqChr(R4.g2);
            if (!qPlaceView(c, 200.0f, 420.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his view"); return; }
            if (!arkTacRawSee(c2)) { if (K.t > 40) rNext("the comrade has no sight from there"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestHold(c2, b[0], b[2]); arkTacTestForceCombat(c); arkTacTestForceCombat(c2);
            R4.step = 3; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (R4.step == 3) { if (K.t < 40) return; R4.t0 = ti; R4.saw = 0; R4.c0 = o2.cfRounds; arkTacTestMagLeft(c, 0); R4.step = 4; K.t = 0; return; }
        if (o.act == ARK_TACT_RELOAD && o2.seeNow && !o2.blockKind && o2.st == ARK_TAC_COMBAT) R4.saw++;   /* he reloads, his comrade has a free line */
        if (ti.coverFires > R4.t0.coverFires) { if (K.t > 90 || o2.cfRounds > R4.c0) { rPass("the comrade covered the reload (%.0f covering rounds, %.0f ticks)", (f32)(o2.cfRounds - R4.c0), (f32)K.t); } return; }
        if (K.t > 4 * TPS) {
            if (R4.saw > 30) issue("arkai_m4 %s cover: he reloaded, a comrade in the fight with a free line (%d ticks) - nobody covered him", aqZn(R4.z), R4.saw);
            rNext("no cover fire (comrade without a free line)");
        }
        return;

    case R_FLANK:   /* #2 */
        if (R4.step == 1) {
            if (arkTacTestLeader(R4.z) < 0) { rSkip("no officer in this zone - not judged"); return; }
            if ((R4.g2 = rMate(c, arkTacTestLeader(R4.z), 60.0f, 500.0f)) < 0) { rSkip("no comrade within 500 auth - not judged"); return; }
            R4.step = 2; K.t = 0; return;
        }
        if (R4.step == 2) {
            c2 = aqChr(R4.g2);
            if (!qPlaceView(c, 220.0f, 450.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestHold(c2, b[0], b[2]); arkTacTestForceCombat(c); arkTacTestForceCombat(c2);
            R4.t0 = ti; R4.c0 = o.m4Moves; R4.c1 = o2.m4Moves; R4.p[0] = b[0]; R4.p[2] = b[2]; R4.c2 = 0;
            R4.step = 3; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        {   s32 fl = (o.m4Moves > R4.c0 && o.m4Last == ARK_M4_FLANK) ? 1 : (o2.m4Moves > R4.c1 && o2.m4Last == ARK_M4_FLANK) ? 2 : 0;
            if (fl) {
                ChrRecord *f = fl == 1 ? c : c2, *s = fl == 1 ? c2 : c; ArkTacChrInfo *of = fl == 1 ? &o : &o2;
                if (!R4.c2) { R4.c2 = 1; R4.a0 = rBear(s, b[0], b[2]); }   /* the supporter's bearing when the order came: he may side-step later */
                if (of->act == ARK_TACT_M4MOVE && K.t < 10 * TPS) return;   /* on his way */
                {   f32 a = rBear(f, b[0], b[2]) - R4.a0;
                    while (a > M_PI_F) a -= M_TAU_F;
                    while (a < -M_PI_F) a += M_TAU_F;
                    a = fabsf(a) * 57.29578f;
                    if (a < 35.0f) issue("arkai_m4 %s flank: the flank ended only %.0f deg off his comrade's line", aqZn(R4.z), a);
                    rPass("flanked: %.0f deg round Bond from his comrade's line, %.0f auth from Bond", a, aqDist2(f, b[0], b[2])); }
                return;
            }
        }
        if (K.t > 12 * TPS) {
            if (ti.flankNone > R4.t0.flankNone) rSkip("no flank spot / route round Bond here (AI checked) - not judged");
            else if (o.rounds == 0 && o2.rounds == 0) rSkip("neither fired (no suppressor) - not judged");
            else if ((o.seeNow || o2.seeNow) && ti.flanks == R4.t0.flanks) { issue("arkai_m4 %s flank: two fighters, one firing, no flank in 12 s", aqZn(R4.z)); rNext("no flank"); }
            else rSkip("sight lost - not judged");
        }
        return;

    case R_MARK:   /* #42 */
        if (R4.step == 1) {
            if ((R4.g2 = rMate(c, -1, 80.0f, 900.0f)) < 0) { rSkip("no comrade within 900 auth - not judged"); return; }
            R4.step = 2; K.t = 0; return;
        }
        if (R4.step == 2) {
            c2 = aqChr(R4.g2);
            if (!qPlaceView(c, 360.0f, 480.0f, 0.0f)) { if (K.t > 40) rNext("no spot 360-480 auth in his view"); return; }
            if (arkTacRawSee(c2)) { if (K.t > 40) rNext("the comrade sees Bond himself"); return; }
            bondAuth(b); arkTacTestGunClass(c, 3); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            {   f32 f[3]; mFeet(c2, f); arkTacTestSearch(c2, f[0] + 40.0f, f[1], f[2] + 40.0f, 0.0f, 0.0f); }
            R4.c0 = o2.marksRecv; R4.step = 3; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (o2.marksRecv > R4.c0) {
            f32 dl = sqrtf((o2.lkx - b[0]) * (o2.lkx - b[0]) + (o2.lkz - b[2]) * (o2.lkz - b[2]));
            if (dl > 80.0f) issue("arkai_m4 %s mark: the marked spot is %.0f auth off Bond", aqZn(R4.z), dl);
            rPass("the rifleman marked Bond for his comrade (spot %.0f auth off, %.0f ticks)", dl, (f32)K.t); return;
        }
        if (K.t > 5 * TPS) { if (o.seeNow && (o2.st == ARK_TAC_SEARCH || (o2.st == ARK_TAC_COMBAT && !o2.seeNow))) issue("arkai_m4 %s mark: a rifleman in view at %.0f auth, a searching comrade - no mark", aqZn(R4.z), mDistB(c)); rNext("no mark"); }
        return;

    case R_BACKUP:   /* #40 */
        if (R4.step == 1) {
            if (rCountCalmNear(c, 250.0f, 2000.0f) == 0) { rSkip("no calm guard 250-2000 auth away - not judged"); return; }
            if (!qPlaceView(c, 200.0f, 420.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c); R4.t0 = ti;
            R4.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (ti.backups > R4.t0.backups) { rPass("radioed for backup: %.0f guard(s) move up (%.0f ticks)", (f32)(ti.backupSent - R4.t0.backupSent), (f32)K.t); return; }
        if (K.t > 4 * TPS) { if (ti.backups == R4.t0.backups && ti.backupSent == R4.t0.backupSent && R4.tries >= 1) lg("arkai_m4 %s backup: no request (zone cooldown / more fighters near)", aqZn(R4.z)); rNext("no backup request"); }
        return;

    case R_OFFICER:   /* #14 */
        if (R4.step == 1) {
            s32 l = arkTacTestLeader(R4.z);
            if (l < 0) { rSkip("no officer in this zone - not judged"); return; }
            if ((R4.g2 = rMate(aqChr(l), -1, 40.0f, 1200.0f)) < 0) { rSkip("no soldier near the officer - not judged"); return; }
            R4.old = l; R4.g = l;
            R4.step = 10; K.t = 0; Q.zt = 0; return;
        }
        if (R4.step == 10) {
            c2 = aqChr(R4.g2);
            if (!qPlaceView(c2, 200.0f, 420.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his comrade's view"); return; }
            bondAuth(b); arkTacTestHold(c2, b[0], b[2]); arkTacTestForceCombat(c2);
            R4.step = 2; K.t = 0; return;
        }
        if (R4.step == 2) { if (K.t < 30) return; R4.t0 = ti; arkTacTestKill(aqChr(R4.old)); R4.step = 3; K.t = 0; return; }
        if (R4.step == 3) {
            if (K.t == 60) { R4.a0 = arkTacTestAccuracy(c2); }
            if (K.t < 90) return;
            if (ti.officerDowns <= R4.t0.officerDowns) { issue("arkai_m4 %s officer: the officer died - the squad never noticed", aqZn(R4.z)); rNext("no chaos"); return; }
            if (ti.chaosTicks <= R4.t0.chaosTicks) issue("arkai_m4 %s officer: no chaos time after the officer fell", aqZn(R4.z));
            R4.step = 4; K.t = 0; return;
        }
        if (arkTacTestLeader(R4.z) >= 0 && arkTacTestLeader(R4.z) != R4.old) {
            if (K.t < 8 * TPS) issue("arkai_m4 %s officer: the new officer took command after only %d ticks (chaos is 10 s)", aqZn(R4.z), K.t + 90);
            rPass("officer down: %.0f ticks without orders, then a new officer (promotions %.0f)", (f32)(K.t + 90), (f32)ti.promotions); return;
        }
        if (K.t > 14 * TPS) { issue("arkai_m4 %s officer: no new officer 15 s after the old one fell", aqZn(R4.z)); rNext("no promotion"); }
        return;

    case R_PICKUP:   /* #51 */
        if (R4.step == 1) {
            if (!qPlaceView(c, 300.0f, 450.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            R4.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (R4.step == 2) { if (K.t < 30) return; R4.c0 = o.pickups; if (!arkTacTestDisarm(c)) { rNext("no gun to drop"); return; } R4.step = 3; K.t = 0; return; }
        if (o.pickups > R4.c0 && o.armed) { rPass("lost his gun, ran to it and picked it up (%.0f ticks, %.0f auth from Bond)", (f32)K.t, mDistB(c)); return; }
        if (K.t > 10 * TPS) {
            if (ti.pickNone > 0 && !o.armed) { rSkip("the dropped gun is not on his floor / too close to Bond (AI checked) - not judged"); return; }
            issue("arkai_m4 %s pickup: lost his gun, armed %d after 10 s (pickups %d, runs %d)", aqZn(R4.z), o.armed, o.pickups - R4.c0, ti.pickRuns); rNext("no pickup");
        }
        return;

    case R_AIM:
        if (R4.step == 1) {
            if (!qPlaceView(c, 150.0f, 380.0f, 0.0f)) { if (K.t > 40) rNext("no spot in his view"); return; }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c);
            R4.step = 2; K.t = 0; R4.saw = 0; return;
        }
        bondAuth(b); face(b[0], b[1], b[2]);
        if (K.t == 6) R4.a0 = arkTacTestAccuracy(c);
        if (o.seeNow) R4.saw++; else R4.saw = 0;
        if (K.t < 200) return;
        {   f32 a1 = arkTacTestAccuracy(c);
            if (R4.saw < 160 || o.supp > 0.05f) { rSkip("sight broken / suppressed meanwhile - not judged"); return; }
            if (a1 < R4.a0 * 1.2f) { issue("arkai_m4 %s aim: tracking 3 s did not settle his aim (%.2f -> %.2f)", aqZn(R4.z), R4.a0, a1); rNext("no aim ramp"); return; }
            rPass("aim settles while he tracks Bond: x%.2f -> x%.2f", R4.a0, a1); }
        return;

    case R_ALARM: {   /* #9 */
        PropRecord *p, *best = NULL; f32 bd = 700.0f, s = SC(), f[3];
        if (R4.step == 1) {
            mFeet(c, f);
            for (p = g_ActivePropsHead; p; p = p->next) {
                f32 d;
                if (p->type != PROP_TYPE_OBJ || !p->obj || (p->obj->obj != PROP_ALARM1 && p->obj->obj != PROP_ALARM2)) continue;
                if (fabsf(p->pos.y / s - f[1]) > 170.0f) continue;
                d = aqDist2(c, p->pos.x / s, p->pos.z / s);
                if (d > 60.0f && d < bd) { bd = d; best = p; }
            }
            if (!best) {   /* test setup: take the zone's calm soldier nearest a box instead */
                PropRecord *q; s32 i, bi = -1; f32 bq = 700.0f;
                for (q = g_ActivePropsHead; q; q = q->next) {
                    if (q->type != PROP_TYPE_OBJ || !q->obj || (q->obj->obj != PROP_ALARM1 && q->obj->obj != PROP_ALARM2)) continue;
                    for (i = 0; i < g_NumChrSlots; i++) {
                        ArkTacChrInfo oi; f32 g[3], d;
                        if (i == R4.g || mWasTried(i) || !aqInfo(i, &oi) || oi.zone != R4.z || oi.st != ARK_TAC_IDLE) continue;
                        mFeet(aqChr(i), g);
                        if (fabsf(q->pos.y / s - g[1]) > 170.0f) continue;
                        d = aqDist2(aqChr(i), q->pos.x / s, q->pos.z / s);
                        if (d > 60.0f && d < bq) { bq = d; bi = i; best = q; }
                    }
                }
                if (!best) { rSkip("no calm soldier within 700 auth of an alarm box - not judged"); return; }
                mMark(R4.g); R4.g = bi; c = aqChr(bi); mFeet(c, f); bd = bq;
            }
            if (alarmIsActive()) alarmDeactivate();
            R4.p[0] = best->pos.x / s; R4.p[2] = best->pos.z / s;
            {   /* Bond on the far side of him from the box, in view (or parked out of view) */
                s32 placed = 0;
                for (s32 k = 0; k < 24 && !placed; k++) {
                    f32 a = rBear(c, R4.p[0], R4.p[2]) + ((k % 7) - 3) * 0.25f, r = 320.0f + (k / 7) * 60.0f, fl = 0;
                    if (placeAt(f[0] + r * sinf(a), f[1] + 40.0f, f[2] + r * cosf(a), &fl) && fabsf(fl - f[1]) < 60.0f) placed = 1;
                }
                if (!placed) { rNext("no spot for Bond away from the box"); return; }
            }
            bondAuth(b); arkTacTestHold(c, b[0], b[2]); arkTacTestForceCombat(c); R4.t0 = ti; R4.c1 = 0;
            R4.step = 2; K.t = 0; return;
        }
        if (ti.alarmsRaised > R4.t0.alarmsRaised) { alarmDeactivate(); rPass("sprinted to the alarm box and sounded it (%.0f ticks, box %.0f auth off)", (f32)K.t, aqDist2(c, R4.p[0], R4.p[2])); return; }
        if (ti.alarmRuns > R4.t0.alarmRuns && !R4.c1) R4.c1 = K.t;   /* the tick his run began (he may fight first) */
        if (R4.c1 && K.t - R4.c1 < 11 * TPS) return;   /* the AI gives the run 600 ticks */
        if (K.t > 12 * TPS || R4.c1) {
            if (ti.alarmRuns > R4.t0.alarmRuns) issue("arkai_m4 %s alarm: ran for the alarm but never sounded it", aqZn(R4.z));
            else if (ti.alarmNone > R4.t0.alarmNone) { alarmDeactivate(); rSkip("no route to the box (AI checked) - not judged"); return; }
            else if (o.st == ARK_TAC_COMBAT && !alarmIsActive()) issue("arkai_m4 %s alarm: a box %.0f auth away, Bond on the other side - no alarm run", aqZn(R4.z), aqDist2(c, R4.p[0], R4.p[2]));
            alarmDeactivate(); rNext("no alarm");
        }
        return; }

    case R_RELAY:   /* #39 */
        if (R4.step == 1) {
            f32 f[3];
            if (rMate(c, -1, 60.0f, 900.0f) < 0) { rSkip("no calm comrade within 900 auth - not judged"); return; }
            if (!mPark(c)) { rNext("nowhere to hide Bond"); return; }
            mFeet(c, f);
            arkTacTestSearch(c, f[0] + 60.0f * sinf(mYaw(c)), f[1], f[2] + 60.0f * cosf(mYaw(c)), 0.0f, 0.0f);
            R4.t0 = ti; R4.step = 2; K.t = 0; return;
        }
        if (ti.relays > R4.t0.relays) { rPass("the search found nothing and handed the next area on (%.0f ticks, relays %.0f)", (f32)K.t, (f32)(ti.relays - R4.t0.relays)); return; }
        if (o.st == ARK_TAC_COMBAT) { rNext("he found Bond - not judged"); return; }
        if (K.t > 22 * TPS || (o.st != ARK_TAC_SEARCH && K.t > 60)) {
            if (o.st != ARK_TAC_SEARCH && rMate(c, -1, 0.0f, 1000.0f) >= 0) issue("arkai_m4 %s relay: a fruitless search, a calm comrade near - no relay", aqZn(R4.z));
            rNext("no relay");
        }
        return;

    case R_WITNESS: {   /* #41 */
        if (R4.step == 0) {
            s32 i, sci = -1;
            for (i = 0; i < g_NumChrSlots; i++) if (!mWasTried(i) && arkTacTestScientist(i) && arkTacTestSciState(i) == 0 && aqAlive(aqChr(i))) { sci = i; break; }
            if (sci < 0) { lg("arkai_m4 witness: no scientist the layer watches (zones 1-3) - not judged"); R4.notJudged[R_WITNESS]++; rTest(R_IDLE); return; }
            R4.g = sci; R4.t0 = ti; R4.step = 1; K.t = 0; Q.zt = 0; return;
        }
        c = aqChr(R4.g);
        if (!aqAlive(c)) { rNext("the scientist died"); return; }
        if (R4.step == 1) {
            if (!qPlaceView(c, 150.0f, 450.0f, 0.0f)) { if (K.t > 40) { mMark(R4.g); R4.g = -1; R4.step = 0; if (++R4.tries >= 4) { R4.notJudged[R_WITNESS]++; lg("arkai_m4 witness: no spot in a scientist's view - not judged"); rTest(R_IDLE); } } return; }
            R4.step = 2; K.t = 0; return;
        }
        bondAuth(b); face(c->prop->pos.x / SC(), b[1], c->prop->pos.z / SC());
        if (ti.witnesses > R4.t0.witnesses) { if (K.t < 90) return; rPass("a scientist saw Bond, shouted (%.0f guard(s) warned), runs off: %.0f", (f32)(ti.witnessWarned - R4.t0.witnessWarned), (f32)(ti.sciFlees - R4.t0.sciFlees)); lg("arkai_m4 witness: flees %d", ti.sciFlees - R4.t0.sciFlees); return; }
        if (K.t > 4 * TPS) { if (arkTacRawSee(c) && arkTacTestScientist(R4.g) && arkTacTestSciState(R4.g) == 0) issue("arkai_m4 witness: a scientist with Bond in view for 4 s never reacted"); mMark(R4.g); R4.g = -1; R4.step = 0; if (++R4.tries >= 4) rTest(R_IDLE); }
        return; }

    case R_IDLE:   /* #12 #50 #49 */
        if (R4.step == 0) {
            f32 f[3];
            if ((R4.g = mPick(1, -1)) < 0 && (R4.g = mPick(2, -1)) < 0) { R4.notJudged[R_IDLE]++; lg("arkai_m4 idle: no idle soldier - not judged"); rTest(R_END); return; }
            c = aqChr(R4.g);
            if (!mPark(c)) { mFeet(c, f); placeAt(f[0] + 1500.0f, f[1] + 60.0f, f[2], NULL); }
            arkTacTestCalmAll(); arkTacTestIdle(1); R4.t0 = ti; R4.step = 1; K.t = 0; return;
        }
        if (K.t < 40 * TPS + 30) return;   /* +30: a chat begun at the 40 s mark has had its first line */
        lg("arkai_m4 idle: 40 s - patrol pauses %d, routine looks %d, chats %d (lines %d)", ti.routinePauses - R4.t0.routinePauses, ti.routineLooks - R4.t0.routineLooks, ti.chats - R4.t0.chats, ti.chatLines - R4.t0.chatLines);
        if (ti.routinePauses + ti.routineLooks == R4.t0.routinePauses + R4.t0.routineLooks) issue("arkai_m4 idle: 40 s calm - no patrol pause and no routine look");
        else R4.ok[R_IDLE]++;
        if (ti.chats - ti.chatBroken > R4.t0.chats - R4.t0.chatBroken && ti.chatLines == R4.t0.chatLines) issue("arkai_m4 idle: a chat without a line (%d begun, %d broken off before the first line)", ti.chats - R4.t0.chats, ti.chatBroken - R4.t0.chatBroken);
        arkTacTestIdle(0); rTest(R_END); return;

    default: break;
    }
    mInputsOff(); arkTacTestQuiet(0); arkTacTestIdle(0);
    lg("arkai_m4: totals - flanks %d (no spot %d, orders %d), cover fires %d (rounds %d), backups %d (sent %d), marks %d (recv %d), relays %d, alarm boxes %d runs %d raised %d, officers down %d, promotions %d, chaos ticks %d, pickups %d (runs %d, none %d), grenades %d, witnesses %d (warned %d, fled %d), pauses %d, looks %d, chats %d",
       ti.flanks, ti.flankNone, ti.flankOrders, ti.coverFires, ti.coverFireRounds, ti.backups, ti.backupSent, ti.marks, ti.markRecv, ti.relays, ti.alarmProps, ti.alarmRuns, ti.alarmsRaised, ti.officerDowns, ti.promotions, ti.chaosTicks, ti.pickups, ti.pickRuns, ti.pickNone, ti.m4Grenades, ti.witnesses, ti.witnessWarned, ti.sciFlees, ti.routinePauses, ti.routineLooks, ti.chats);
    {   char buf[400]; s32 n = 0;
        for (s32 t = R_ROLES; t < R_END; t++) n += snprintf(buf + n, sizeof buf - n, "%s%s %d%s", t ? " | " : "", kR[t], R4.ok[t], R4.notJudged[t] ? " (nj)" : "");
        lg("arkai_m4: results - %s", buf); }
    for (s32 t = R_COVER; t < R_END; t++)
        if (R4.ran[t] && !R4.ok[t] && !R4.notJudged[t]) issue("arkai_m4: %s never passed", kR[t]);
    if (ti.roundsBlockedFired) issue("arkai_m4: %d rounds fired without a clear line (blind fire excluded)", ti.roundsBlockedFired);
    if (ti.stepsHeard) issue("arkai_m4: %d footsteps heard (footstep hearing is off)", ti.stepsHeard);
    finish("arkai_m4 complete");
}
