/* ------------------------------------------------------------------ M4: squad tactics, roles, alarms & routines (007 only)
 * Included by port_ark_ai_tac.c (uses its statics). Env GE_ARK_TAC_M4=0 = the M3 behaviour. Fair: every piece works from
 * what a guard really sees, hears on the radio or was told by a comrade who saw Bond - no X-ray, no footsteps.
 *   #2  flank & move up: while a comrade keeps Bond busy (fires), a second guard runs to a spot 65-110 deg round Bond
 *   #6  roles: one officer per zone (an officer body first), elite troopers (special-forces bodies + every 4th soldier on 007),
 *       scientists are witnesses (#41)
 *   #9  an alarm box close by and away from Bond: a guard sprints to it and sounds it (stock alarm)
 *   #12 #50 routine: a patrol pauses at corners / doors and looks round, a standing guard looks left / right now and then
 *   #14 the officer coordinates (flank orders, cover fire, backup); without him the squad is briefly chaotic (10 s:
 *       worse aim, no coordination), then the next man takes command
 *   #38 cover fire: a comrade reloads - the nearest fighter with a free line shoots on without rests
 *   #39 relay search: a fruitless search hands the next area to a calm comrade nearby (twice at most)
 *   #40 backup: a guard fighting alone (or as one of two) radios for backup - up to 3 calm guards move up to the last
 *       known spot
 *   #42 marking: a guard on a high post / with a rifle at range who sees Bond radios Bond's spot to his comrades
 *   #49 two calm guards standing close chat a little (English lines) - a bit slower to notice Bond meanwhile
 *   #51 a guard who lost his gun runs to a gun lying on the floor (not near Bond) and picks it up
 *   aim: settles while he keeps Bond in sight (worse first rounds, better after ~2.5 s), worse on a running Bond;
 *   grenades: Bond dug in behind partial cover / standing still in view, nobody of his own close to Bond -> a grenade */
#include "game/propobj.h"
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 propId, ITEM_IDS item, s32 flags);
static s32 s_m4Env = -2, s_testIdle = 1;
s32 arkTacM4On(void)
{
    if (s_m4Env == -2) { const char *e = getenv("GE_ARK_TAC_M4"); s_m4Env = (e && e[0]) ? (e[0] != '0') : 1; }
    return s_m4Env && arkTacM3On();
}
#define M4_CHAOS        600      /* ticks without coordination after the officer fell */
#define M4_FLANK_ZONE   420
#define M4_BACKUP_CD    1800
#define M4_ALARM_CD     1800
#define M4_NADE_CD      1200
#define M4_CHAT_CD      2400
static struct {
    s32 leader[4], leaderNum[4], hadLeader[4], chaosT[4], flankT[4], backupT[4], alarmT[4], nadeT[4], relayT[4], lastT, chatT, frame;
    f32 bsx, bsz; s32 bStillT;
    struct { s16 num; u8 st; s32 t; f32 gx, gz; } sci[TSLOTS];
} G4;
static const char *const kChat[][2] = {
    { "Quiet night.", "Too quiet. I don't like it." },
    { "Any word from the dam?", "Nothing. Keep your eyes open." },
    { "Cold enough for you?", "Stop complaining and watch the door." },
    { "When's the shift change?", "Two hours. Stay sharp." },
    { "Did you hear something?", "Just the wind. Probably." },
    { "The colonel's in a mood today.", "Then don't give him a reason." },
};
static void m4Reset(void) { s32 z; memset(&G4, 0, sizeof G4); for (z = 0; z < 4; z++) G4.leader[z] = -1; }
static s32 m4Zone(ChrRecord *c) { s32 z = zoneOf(c); return (z >= 1 && z <= 3) ? z : 0; }
static s32 m4Chaos(s32 z) { return z > 0 && G4.chaosT[z] > 0; }
static s32 m4EliteBody(s32 b) { return b == BODY_Siberian_Special_Forces || b == BODY_Special_Operations_Uniform || b == BODY_Janus_Special_Forces || b == BODY_Arctic_Commando || b == BODY_Moonraker_Elite_1_Male || b == BODY_Moonraker_Elite_2_Female; }
static s32 m4OfficerBody(s32 b) { return b == BODY_Russian_Commandant || b == BODY_Naval_Officer; }
static s32 m4Role(const ChrRecord *c)
{
    s32 z = m4Zone((ChrRecord *)c), i = slotOf(c);
    if (z && i >= 0 && G4.leader[z] == i) return ARK_ROLE_OFFICER;
    if (m4EliteBody(c->bodynum) || ((u32)(u16)c->chrnum % 4u) == 1u) return ARK_ROLE_ELITE;
    return ARK_ROLE_TROOPER;
}
static f32 m4Dist(ChrRecord *a, ChrRecord *b) { f32 ax, ay, az, bx, by, bz; authOf(a, &ax, &ay, &az); authOf(b, &bx, &by, &bz); return sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz)); }
/* where he thinks Bond is: in view his real spot, else the last known one */
static void m4Target(ChrRecord *c, Tac *t, f32 *x, f32 *y, f32 *z) { if (!t->hasLk || (t->seeNow && lineToBond(c, 0))) bondFeet(x, y, z); else { *x = t->lkx; *y = t->lky; *z = t->lkz; } (void)c; }
static void m4Say(ChrRecord *c, const char *who, const char *txt)
{   /* a free line (chatter): the call-out rules for showing it (range, gap), always in the log */
    char buf[96]; s32 now = g_GlobalTimer; f32 d, ax, ay, az;
    if (!c || !haveBond()) return;
    G.st.chatLines++;
    d = distBond(c); authOf(c, &ax, &ay, &az);
    printf(TAC ": chr 0x%x says \"%s\" (%.0f auth)\n", (u32)(u16)c->chrnum, txt, d);
    if (d > CALL_RANGE || (d > 300.0f && !arkAiPointSeen(ax, ay - 22.0f, az)) || (G.lastCallT && now - G.lastCallT < CALL_GAP / 2) || display_statusbar >= 2) return;
    G.lastCallT = now;
    snprintf(buf, sizeof buf, "%s: %s\n", who, txt);
    hudmsgBottomShow(buf);
}
static void m4TurnYaw(ChrRecord *c, f32 yaw, f32 step) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); turnToward(c, ax + sinf(yaw) * 100.0f, az + cosf(yaw) * 100.0f, step); }
static void m4Move(ChrRecord *c, Tac *t, s32 kind, f32 x, f32 z)
{
    if (t->act != ARK_TACT_NONE) endAct(c, t);
    chrStopFiring(c);
    t->act = ARK_TACT_M4MOVE; t->actT = 0; t->gx = x; t->gz = z; t->goalOn = 1;
    t->m4Moves++; t->m4Last = kind; t->m4Retry = 0; G.st.m4Moves++;
}
/* ---- timers (every tick of an enrolled guard) ---- */
static void m4Timers(ChrRecord *c, Tac *t, s32 dt)
{
    if (t->flankCd > 0) t->flankCd -= dt;
    if (t->cfT > 0 && (t->cfT -= dt) <= 0) t->cfT = 0;
    if (t->markCd > 0) t->markCd -= dt;
    if (t->pickCd > 0) t->pickCd -= dt;
    if (calm(t)) t->idleCd -= dt;
    if (t->st == ARK_TAC_COMBAT && t->seeNow) t->trackT += dt; else if (t->st != ARK_TAC_COMBAT || t->lostT > 30) t->trackT = 0;
    if (!t->reloadPending && t->act != ARK_TACT_RELOAD) t->cfAsked = 0;   /* (cfAsked: 0 ask now, >0 ticks to the next ask, 100000 covered) */
    (void)c;
}
/* ---- #6 #14 officers, chaos, promotion; #49 chatter pairs; #41 scientists (once a frame) ---- */
static void m4Sci(void);
static void m4Frame(void)
{
    s32 now = g_GlobalTimer, dt = G4.lastT ? now - G4.lastT : 1, z, i;
    f32 bx, by, bz;
    if (dt < 0 || dt > 20) dt = dt < 0 ? 0 : 20;
    G4.lastT = now; G4.frame++;
    if (G4.chatT > 0) G4.chatT -= dt;
    for (z = 1; z <= 3; z++) {
        if (G4.chaosT[z] > 0) { G4.chaosT[z] -= dt; G.st.chaosTicks += dt; }
        if (G4.flankT[z] > 0) G4.flankT[z] -= dt;
        if (G4.backupT[z] > 0) G4.backupT[z] -= dt;
        if (G4.alarmT[z] > 0) G4.alarmT[z] -= dt;
        if (G4.nadeT[z] > 0) G4.nadeT[z] -= dt;
        if (G4.relayT[z] > 0) G4.relayT[z] -= dt;
    }
    if (haveBond()) {   /* Bond standing still (a grenade on a dug-in Bond) */
        bondFeet(&bx, &by, &bz);
        if ((bx - G4.bsx) * (bx - G4.bsx) + (bz - G4.bsz) * (bz - G4.bsz) > 25.0f * 25.0f) { G4.bsx = bx; G4.bsz = bz; G4.bStillT = 0; } else G4.bStillT += dt;
    }
    if (!g_ChrSlots) return;
    for (z = 1; z <= 3; z++) {
        s32 l = G4.leader[z];
        if (l >= 0) {
            ChrRecord *c = &g_ChrSlots[l];
            if (c->chrnum != G4.leaderNum[z] || (!dying(c) && !arkAiIsTac(c))) { G4.leader[z] = -1; continue; }   /* a scene took him / the slot is reused */
            if (dying(c)) {   /* #14: the officer is down - no coordination for a while */
                s32 j, best = -1; f32 bd = 900.0f;
                G4.leader[z] = -1; G4.chaosT[z] = M4_CHAOS; G.st.officerDowns++;
                for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
                    Tac *u = tacAt(j);
                    if (!u || calm(u) || m4Zone(&g_ChrSlots[j]) != z) continue;
                    if (m4Dist(&g_ChrSlots[j], c) < bd) { bd = m4Dist(&g_ChrSlots[j], c); best = j; }
                }
                printf(TAC ": the officer of zone %d (chr 0x%x) is down - the squad is without orders for %d ticks\n", z, (u32)(u16)c->chrnum, M4_CHAOS);
                if (best >= 0) say(&g_ChrSlots[best], ARK_CALL_OFFDOWN);
            }
            continue;
        }
        if (G4.chaosT[z] > 0 || ((G4.frame + z) % 30) != 0) continue;
        {   /* a new officer: an officer body first, else the first soldier of the zone */
            s32 j, pick = -1;
            for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
                ChrRecord *o = &g_ChrSlots[j];
                if (!tacAt(j) || m4Zone(o) != z) continue;
                if (pick < 0 || (m4OfficerBody(o->bodynum) && !m4OfficerBody(g_ChrSlots[pick].bodynum))) pick = j;
            }
            if (pick < 0) continue;
            G4.leader[z] = pick; G4.leaderNum[z] = g_ChrSlots[pick].chrnum;
            printf(TAC ": zone %d officer: chr 0x%x (%s)%s\n", z, (u32)(u16)g_ChrSlots[pick].chrnum, m4OfficerBody(g_ChrSlots[pick].bodynum) ? "officer uniform" : "senior soldier", G4.hadLeader[z] ? " - takes command" : "");
            if (G4.hadLeader[z]) { Tac *u = tacAt(pick); G.st.promotions++; if (u && !calm(u)) say(&g_ChrSlots[pick], ARK_CALL_COMMAND); }
            G4.hadLeader[z] = 1;
        }
    }
    if ((G4.frame % 60) == 0) {
        s32 n = 0, e = 0;
        for (z = 1; z <= 3; z++) n += G4.leader[z] >= 0;
        for (i = 0; i < g_NumChrSlots && i < TSLOTS; i++) if (tacAt(i) && m4Role(&g_ChrSlots[i]) == ARK_ROLE_ELITE) e++;
        G.st.officers = n; G.st.elites = e;
    }
    /* #49: two calm guards standing close - a short chat */
    if (s_testIdle && G4.chatT <= 0 && (G4.frame % 30) == 0) {
        s32 a, b;
        for (a = 0; a < g_NumChrSlots && a < TSLOTS; a++) {
            Tac *ta = tacAt(a); ChrRecord *ca = &g_ChrSlots[a];
            if (!ta || ta->st != ARK_TAC_IDLE || ta->idleAct || ca->actiontype != ACT_STAND || ta->aware > 0.2f) continue;
            for (b = a + 1; b < g_NumChrSlots && b < TSLOTS; b++) {
                Tac *tb = tacAt(b); ChrRecord *cb = &g_ChrSlots[b]; f32 ax, ay, az, bx2, by2, bz2;
                if (!tb || tb->st != ARK_TAC_IDLE || tb->idleAct || cb->actiontype != ACT_STAND || tb->aware > 0.2f) continue;
                authOf(ca, &ax, &ay, &az); authOf(cb, &bx2, &by2, &bz2);
                if (fabsf(ay - by2) > 50.0f || (ax - bx2) * (ax - bx2) + (az - bz2) * (az - bz2) > 150.0f * 150.0f || ca->prop->rooms[0] != cb->prop->rooms[0]) continue;
                {
                    s32 k = rnd(0, (s32)(sizeof kChat / sizeof kChat[0]) - 1), len = rnd(300, 420);
                    ta->idleAct = 3; ta->idleT = 0; ta->idleLen = len; ta->chatWith = b; ta->idlePh = k; ta->baseYaw = getsubroty(ca->model);
                    tb->idleAct = 3; tb->idleT = 0; tb->idleLen = len; tb->chatWith = a; tb->idlePh = 100 + k; tb->baseYaw = getsubroty(cb->model);
                    ta->chats++; tb->chats++; G.st.chats++; G.st.chatPairs++; G4.chatT = M4_CHAT_CD;
                    printf(TAC ": chr 0x%x and chr 0x%x chat (%.0f auth apart)\n", (u32)(u16)ca->chrnum, (u32)(u16)cb->chrnum, sqrtf((ax - bx2) * (ax - bx2) + (az - bz2) * (az - bz2)));
                    break;
                }
            }
            if (G4.chatT > 0) break;
        }
    }
    m4Sci();
}
/* ---- #12 #50 #49 calm: routine pauses / looks, the chat ---- */
static void m4Idle(ChrRecord *c, Tac *t, s32 dt)
{
    f32 yaw, ax, ay, az;
    if (reacting(c) || !c->model) return;
    yaw = getsubroty(c->model);
    if (!s_testIdle) { if (t->idleAct) { if (t->idleAct == 1) restorePatrol(c, t); t->idleAct = 0; } return; }
    if (!t->yawT) { t->yawT = 1; t->idleCd = rnd(240, 720); t->lastYaw = yaw; }
    if (t->idleAct == 0) {
        if (c->actiontype == ACT_PATROL) {
            s32 corner = 0, door = 0;
            if ((t->yawT += dt) >= 20) { corner = fabsf(wrapPi(yaw - t->lastYaw)) > 0.6f; t->lastYaw = yaw; t->yawT = 1; }
            if (t->idleCd <= 0) {
                s32 i, n = arkEnvDoorCount();
                authOf(c, &ax, &ay, &az);
                for (i = 0; i < n && !door; i++) { f32 x, y, z, fr; if (arkEnvDoorAt(i, &x, &y, &z, &fr) && fabsf(y - (ay - 22.0f)) < 80.0f && (x - ax) * (x - ax) + (z - az) * (z - az) < 70.0f * 70.0f) door = 1; }
            }
            if (t->idleCd <= 0 && (corner || door || t->idleCd < -1500)) {
                if (!t->path) t->path = c->act_patrol.path;
                stand(c);
                t->idleAct = 1; t->idleT = 0; t->idleLen = rnd(100, 170); t->baseYaw = yaw; t->lookYaw = yaw + (rnd(0, 1) ? 1.0f : -1.0f) * (f32)rnd(25, 45) / DEG; t->idlePh = 0;
                if (rnd(0, 2) == 0 && extOnce(c, PORT_ANIMEXT_GUARD_LOOKAROUND, 1.0f)) t->idlePh = 9;
                t->routines++; G.st.routinePauses++;
                printf(TAC ": chr 0x%x pauses on his patrol (%s) and looks round\n", (u32)(u16)c->chrnum, door ? "a door" : corner ? "a corner" : "a long stretch");
            }
        } else if (c->actiontype == ACT_STAND && t->idleCd <= 0) {
            t->idleAct = 2; t->idleT = 0; t->idleLen = rnd(150, 240); t->baseYaw = yaw; t->lookYaw = yaw + (rnd(0, 1) ? 1.0f : -1.0f) * (f32)rnd(25, 45) / DEG; t->idlePh = 0;
            t->routines++; G.st.routineLooks++;
        }
        return;
    }
    t->idleT += dt;
    if (t->idleAct == 3) {   /* the chat */
        Tac *u = tacAt(t->chatWith); ChrRecord *o = &g_ChrSlots[t->chatWith];
        s32 k = t->idlePh % 100, second = t->idlePh >= 100;
        if (!u || u->idleAct != 3 || !calm(u)) { if (t->idleT < 20) G.st.chatBroken++; t->idleAct = 0; t->idleCd = rnd(600, 1200); return; }   /* broken off before the first line */
        if (c->actiontype == ACT_STAND) { authOf(o, &ax, &ay, &az); turnToward(c, ax, az, 0.05f * dt); }
        if (!second && t->idleT - dt < 20 && t->idleT >= 20) m4Say(c, "Soldier", kChat[k][0]);
        if (second && t->idleT - dt < 160 && t->idleT >= 160) m4Say(c, "Soldier", kChat[k][1]);
        if (t->idleT >= t->idleLen) { t->idleAct = 0; t->idleCd = rnd(600, 1200); }
        return;
    }
    if (t->idlePh == 9) { if (c->actiontype == ACT_ANIM && t->idleT < 240) return; }
    else if (c->actiontype == ACT_STAND) {
        if (t->idleT < t->idleLen * 35 / 100) m4TurnYaw(c, t->lookYaw, 0.03f * dt);
        else if (t->idleT > t->idleLen * 65 / 100) m4TurnYaw(c, t->baseYaw, 0.03f * dt);
    }
    if (t->idleT >= t->idleLen) {
        if (c->actiontype == ACT_ANIM) stand(c);
        if (t->idleAct == 1) restorePatrol(c, t);
        t->idleAct = 0; t->idleCd = rnd(600, 1200);
    }
}
/* ---- #38 cover fire for a comrade's reload ---- */
static s32 m4CoverMe(ChrRecord *c, Tac *t)
{
    s32 j, me = slotOf(c), z = m4Zone(c), best = -1; f32 bd = 700.0f;
    if (m4Chaos(z)) return 0;
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        Tac *u = tacAt(j); f32 d;
        if (j == me || !u || u->st != ARK_TAC_COMBAT || !u->seeNow || u->blockKind || u->act != ARK_TACT_NONE || u->cfT > 0) continue;
        if ((d = m4Dist(&g_ChrSlots[j], c)) < bd) { bd = d; best = j; }
    }
    if (best < 0) return 0;
    { Tac *u = tacAt(best); u->cfT = 210; u->pauseT = 0; t->cfGiven++; G.st.coverFires++;
      say(&g_ChrSlots[best], ARK_CALL_COVERING);
      printf(TAC ": chr 0x%x covers chr 0x%x's reload (%.0f auth apart) - fires on without rests\n", (u32)(u16)g_ChrSlots[best].chrnum, (u32)(u16)c->chrnum, bd); }
    return 1;
}
/* ---- #42 a spotter marks Bond for the others ---- */
static void m4Mark(ChrRecord *c, Tac *t)
{
    f32 bx, by, bz, ax, ay, az, d = distBond(c);
    s32 cls = m3Cls(c, t), j, me = slotOf(c), n = 0;
    bondFeet(&bx, &by, &bz); authOf(c, &ax, &ay, &az);
    if (!(m3High(c, by) || cls == 5 || (cls == 3 && d > 350.0f))) return;
    if (!t->seeNow || !bondviewGetVisibleToGuardsFlag() || !lineToBond(c, 0) || smokeToBond(c)) return;   /* he marks only what he sees THIS tick: no stale sight, no X-ray */
    t->markCd = 180;
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        ChrRecord *o = &g_ChrSlots[j]; Tac *u = tacAt(j); f32 ox, oy, oz;
        if (j == me || !u) continue;
        if (!((u->st == ARK_TAC_COMBAT && !u->seeNow) || u->st == ARK_TAC_SEARCH)) continue;
        authOf(o, &ox, &oy, &oz);
        if (fabsf(oy - ay) > 400.0f || (ox - ax) * (ox - ax) + (oz - az) * (oz - az) > RADIO_RANGE * RADIO_RANGE) continue;
        if (u->st == ARK_TAC_SEARCH) {
            if ((bx - u->lkx) * (bx - u->lkx) + (bz - u->lkz) * (bz - u->lkz) < 100.0f * 100.0f) continue;
            u->lkvx = u->lkvz = 0.0f;
            searchAt(o, u, bx, by, bz, -1, "a spotter marked Bond");
        } else { u->lkx = bx; u->lky = by; u->lkz = bz; u->hasLk = 1; u->lkT = g_GlobalTimer; }
        u->marksRecv++; G.st.markRecv++; n++;
    }
    if (n) { G.st.marks++; say(c, ARK_CALL_MARK); printf(TAC ": chr 0x%x (%s) marks Bond's spot for %d comrade(s)\n", (u32)(u16)c->chrnum, m3High(c, by) ? "high post" : "rifle at range", n); }
}
/* ---- #40 backup for a lone fighter ---- */
static void m4Backup(ChrRecord *c, Tac *t)
{
    s32 j, me = slotOf(c), z = m4Zone(c), fighters = 0, n = 0, pick[3] = { -1, -1, -1 }; f32 pd[3] = { 1e9f, 1e9f, 1e9f };
    f32 ax, ay, az;
    if (!z || G4.backupT[z] > 0 || m4Chaos(z)) return;
    authOf(c, &ax, &ay, &az);
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) { Tac *u = tacAt(j); if (u && u->st == ARK_TAC_COMBAT && m4Dist(&g_ChrSlots[j], c) < 700.0f) fighters++; }
    if (fighters > 2) return;
    G4.backupT[z] = M4_BACKUP_CD;
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        Tac *u = tacAt(j); ChrRecord *o = &g_ChrSlots[j]; f32 ox, oy, oz, d; s32 k;
        if (j == me || !u || m4Zone(o) != z || !(calm(u) || u->st == ARK_TAC_SECURE || u->st == ARK_TAC_SUSP)) continue;
        authOf(o, &ox, &oy, &oz);
        d = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az));
        if (d < 250.0f || d > 2000.0f || fabsf(oy - ay) > 300.0f) continue;
        for (k = 0; k < 3; k++) if (d < pd[k]) { s32 q; for (q = 2; q > k; q--) { pd[q] = pd[q - 1]; pick[q] = pick[q - 1]; } pd[k] = d; pick[k] = j; break; }
    }
    for (j = 0; j < 3; j++) {
        Tac *u; ChrRecord *o;
        if (pick[j] < 0 || !(u = tacAt(pick[j]))) continue;
        o = &g_ChrSlots[pick[j]];
        u->stimKind = ARK_EV_RADIO; u->stimPrio = arkEnvPrio(ARK_EV_RADIO);
        searchAt(o, u, t->lkx + (f32)rnd(-60, 60), t->lky, t->lkz + (f32)rnd(-60, 60), -1, "backup request");
        u->backupRecv++; G.st.backupSent++; n++;
    }
    if (n) { G.st.backups++; say(c, ARK_CALL_BACKUP); printf(TAC ": chr 0x%x fights with %d man(s) - radios for backup: %d guard(s) move up to the last known spot\n", (u32)(u16)c->chrnum, fighters, n); }
    else G4.backupT[z] = 600;
}
/* ---- #51 an empty hand ---- */
static PropRecord *m4FloorGun(f32 x, f32 y, f32 z, f32 r, f32 bx, f32 bz, f32 keepOff)
{
    PropRecord *p, *best = NULL; f32 s = sc(), bd = r * r;
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 px, py, pz, d; s32 lo, hi, mag;
        if (p->type != PROP_TYPE_WEAPON || !p->weapon || !p->obj || p->parent || p->weapon->timer > 0) continue;
        if (!gunClass(p->weapon->weaponnum, &lo, &hi, &mag)) continue;
        px = p->pos.x / s; py = p->pos.y / s; pz = p->pos.z / s;
        if (fabsf(py - y) > 70.0f) continue;
        if (keepOff > 0.0f && (px - bx) * (px - bx) + (pz - bz) * (pz - bz) < keepOff * keepOff) continue;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}
static s32 m4Unarmed(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, s = sc(), gx, gz; PropRecord *p;
    if (t->pickCd > 0 || t->act != ARK_TACT_NONE || reacting(c) || c->actiontype == ACT_ANIM) return 0;
    t->pickCd = 240;
    authOf(c, &ax, &ay, &az); m4Target(c, t, &bx, &by, &bz);
    if ((p = m4FloorGun(ax, ay - 22.0f, az, 450.0f, bx, bz, 120.0f)) != NULL && plotTo(c, p->pos.x / s, ay - 22.0f, p->pos.z / s, SPEED_RUN)) {
        m4Move(c, t, ARK_M4_PICK, p->pos.x / s, p->pos.z / s); t->pkx = p->pos.x / s; t->pkz = p->pos.z / s;
        G.st.pickRuns++; say(c, ARK_CALL_UNARMED);
        printf(TAC ": chr 0x%x has no gun - runs to item %d on the floor %.0f auth away\n", (u32)(u16)c->chrnum, p->weapon->weaponnum, distTo(c, t->pkx, t->pkz));
        return 1;
    }
    G.st.pickNone++;
    if (!t->retreated && m3SpotAway(c, bx, bz, 150.0f, 280.0f, &gx, &gz) && m3Run(c, gx, gz)) {
        t->retreated = 1; m3Act(c, t, ARK_TACT_RETREAT, gx, gz);
        printf(TAC ": chr 0x%x has no gun and none lies near - falls back\n", (u32)(u16)c->chrnum);
        return 1;
    }
    return 0;
}
static void m4Take(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az; PropRecord *p; s32 item, prop;
    authOf(c, &ax, &ay, &az);
    if (chrItem(c) >= 0) return;
    if (!(p = m4FloorGun(ax, ay - 22.0f, az, 45.0f, 0, 0, 0)) && !(p = m4FloorGun(t->pkx, ay - 22.0f, t->pkz, 45.0f, 0, 0, 0))) { printf(TAC ": chr 0x%x: the gun is gone\n", (u32)(u16)c->chrnum); return; }
    item = p->weapon->weaponnum; prop = p->obj->obj;
    objFreePermanently(p->obj, TRUE);
    chrGiveWeapon(c, prop, (ITEM_IDS)item, 0);
    if (chrItem(c) >= 0) {
        t->pickups++; G.st.pickups++; t->magN = 0; t->magMax = 0; t->reloadPending = 0; t->burstN = 0; armGun(t, c);
        say(c, ARK_CALL_GUN);
        printf(TAC ": chr 0x%x picks up item %d from the floor\n", (u32)(u16)c->chrnum, item);
    } else printf(TAC ": chr 0x%x: the pickup of item %d failed\n", (u32)(u16)c->chrnum, item);
}
/* ---- COMBAT, before M3: 1 = the tick is his ---- */
static s32 m4Pre(ChrRecord *c, Tac *t, s32 dt)
{
    if (chrItem(c) < 0) return m4Unarmed(c, t);
    if ((t->reloadPending || t->act == ARK_TACT_RELOAD) && t->cfAsked <= 0) { t->cfAsked = m4CoverMe(c, t) ? 100000 : 15; }   /* asks again every 15 ticks while he reloads until somebody covers him */
    else if (t->cfAsked > 0 && t->cfAsked < 100000) t->cfAsked -= dt;
    if (s_testQuiet) return 0;
    if (t->seeNow && t->markCd <= 0) m4Mark(c, t);
    if (t->hasLk && (t->seeNow || t->lostT < 120)) m4Backup(c, t);
    return 0;
}
/* ---- #9 the alarm ---- */
static PropRecord *m4Alarm(f32 x, f32 y, f32 z, f32 r0, f32 r1, f32 tx, f32 tz, s32 *count)
{
    PropRecord *p, *best = NULL; f32 s = sc(), bd = r1 * r1; s32 n = 0;
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 px, py, pz, d, dt2;
        if (p->type != PROP_TYPE_OBJ || !p->obj || (p->obj->obj != PROP_ALARM1 && p->obj->obj != PROP_ALARM2)) continue;
        n++;
        px = p->pos.x / s; py = p->pos.y / s; pz = p->pos.z / s;
        if (fabsf(py - y) > 150.0f) continue;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        dt2 = (px - tx) * (px - tx) + (pz - tz) * (pz - tz);
        if (d < r0 * r0 || d > bd || sqrtf(dt2) < sqrtf(d) + 60.0f) continue;   /* never toward Bond */
        bd = d; best = p;
    }
    if (count) *count = n;
    return best;
}
static s32 m4AlarmRun(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, s = sc(), px, pz, k, l; s32 z = m4Zone(c), n = 0; PropRecord *p;
    if (!z || alarmIsActive() || G4.alarmT[z] > 0 || !t->hasLk || ((g_GlobalTimer + (s32)t->num) & 31) != 0) return 0;
    if (t->seeNow && distBond(c) < 300.0f) return 0;   /* Bond close in view: he fights */
    authOf(c, &ax, &ay, &az); m4Target(c, t, &bx, &by, &bz);
    p = m4Alarm(ax, ay, az, 40.0f, 700.0f, bx, bz, &n);
    G.st.alarmProps = n;
    if (!p) return 0;
    {   /* a floor spot in front of the box (on the wall): the side toward him first, then round it */
        f32 ox = p->pos.x / s, oz = p->pos.z / s, base = atan2f(ax - ox, az - oz); s32 ok = 0, i;
        l = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az));
        for (i = 0; i < 16 && !ok; i++) {
            f32 a = base + (f32)((i & 1) ? -((i + 1) / 2) : (i / 2)) * 0.5f, r = i < 8 ? 35.0f : 55.0f, fy = 0;
            px = ox + r * sinf(a); pz = oz + r * cosf(a);
            if (!tileAt(px, ay - 22.0f, pz, &fy) || fabsf(fy / s - (ay - 22.0f)) > 60.0f) continue;
            ok = plotTo(c, px, fy / s, pz, SPEED_RUN);
        }
        if (!ok) { G.st.alarmNone++; G4.alarmT[z] = 300; return 0; }
        (void)k;
    }
    m4Move(c, t, ARK_M4_ALARM, px, pz);
    t->m4Px = p->pos.x / s; t->m4Pz = p->pos.z / s;   /* the box he runs for */
    G4.alarmT[z] = M4_ALARM_CD; G.st.alarmRuns++; say(c, ARK_CALL_ALARM);
    printf(TAC ": chr 0x%x sprints to the alarm %.0f auth away\n", (u32)(u16)c->chrnum, l);
    return 1;
}
/* ---- #2 the flank ---- */
static s32 m4Flank(ChrRecord *c, Tac *t)
{
    static const f32 kDeg[4] = { 85.0f, 70.0f, 100.0f, 110.0f };
    f32 ax, ay, az, bx, by, bz, ux, uy, uz, base, side, r, d, s = sc();
    s32 z = m4Zone(c), j, me = slotOf(c), sup = -1, k, now = g_GlobalTimer; f32 sd = 700.0f;
    if (!z || m4Chaos(z) || G4.leader[z] < 0 || G4.flankT[z] > 0 || t->flankCd > 0 || !t->hasLk || t->holdT > 0) return 0;
    if (m4Role(c) == ARK_ROLE_OFFICER) return 0;
    authOf(c, &ax, &ay, &az); m4Target(c, t, &bx, &by, &bz);
    if (m3High(c, by)) return 0;
    d = sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
    if (d < 150.0f || d > 750.0f) return 0;
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {   /* the comrade who keeps Bond busy */
        Tac *u = tacAt(j); f32 dd;
        if (j == me || !u || u->st != ARK_TAC_COMBAT || !u->seeNow || !u->lastRoundT || now - u->lastRoundT > 120) continue;
        if ((dd = m4Dist(&g_ChrSlots[j], c)) < sd) { sd = dd; sup = j; }
    }
    if (sup < 0) return 0;
    t->flankCd = 300;
    authOf(&g_ChrSlots[sup], &ux, &uy, &uz);
    base = atan2f(ux - bx, uz - bz);
    side = wrapPi(atan2f(ax - bx, az - bz) - base) >= 0.0f ? 1.0f : -1.0f;
    r = d * 0.8f; if (r < 160.0f) r = 160.0f; if (r > 320.0f) r = 320.0f;
    for (k = 0; k < 4; k++) {
        f32 a = base + side * kDeg[k] / DEG, x = bx + r * sinf(a), zz = bz + r * cosf(a), fy = 0;
        if (!tileAt(x, by, zz, &fy) || fabsf(fy / s - by) > 60.0f || arkTacHazardNear(x, zz, M3_HAZ_R)) continue;
        if ((x - ax) * (x - ax) + (zz - az) * (zz - az) > 520.0f * 520.0f) continue;
        if (!plotTo(c, x, by, zz, SPEED_RUN)) continue;
        m4Move(c, t, ARK_M4_FLANK, x, zz);
        t->flankCd = 900; t->flanks++; G4.flankT[z] = M4_FLANK_ZONE; G.st.flanks++;
        { Tac *u = tacAt(sup); if (u && u->cfT < 240) u->cfT = 240; }   /* the comrade keeps him pinned meanwhile */
        { s32 l = G4.leader[z]; if (l >= 0 && l != me && tacAt(l) && tacAt(l)->st == ARK_TAC_COMBAT) { G.st.flankOrders++; say(&g_ChrSlots[l], ARK_CALL_FLANKHIM); } else say(c, side > 0 ? ARK_CALL_FLANKR : ARK_CALL_FLANKL); }
        printf(TAC ": chr 0x%x flanks: %.0f deg round Bond from chr 0x%x's line, %.0f auth from Bond\n", (u32)(u16)c->chrnum, kDeg[k], (u32)(u16)g_ChrSlots[sup].chrnum, r);
        return 1;
    }
    G.st.flankNone++;
    return 0;
}
/* ---- grenades on a dug-in Bond ---- */
static s32 m4Nade(ChrRecord *c, Tac *t)
{
    s32 z = m4Zone(c), j; f32 d, bx, by, bz; u8 gp;
    if (!z || !t->seeNow || c->grenadeprob == 0 || G4.nadeT[z] > 0 || ((g_GlobalTimer + (s32)t->num) & 15) != 0) return 0;
    d = distBond(c);
    if (d < 200.0f || d > 550.0f || !(partialCover(c) || G4.bStillT > 240)) return 0;
    bondFeet(&bx, &by, &bz);
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {   /* never with one of his own near Bond */
        ChrRecord *o = &g_ChrSlots[j]; f32 ox, oy, oz;
        if (o == c || !o->model || !o->prop || dying(o) || o->prop->type != PROP_TYPE_CHR) continue;
        authOf(o, &ox, &oy, &oz);
        if ((ox - bx) * (ox - bx) + (oz - bz) * (oz - bz) < 200.0f * 200.0f && fabsf(oy - 22.0f - by) < 150.0f) return 0;
    }
    G4.nadeT[z] = M4_NADE_CD;
    gp = c->grenadeprob; c->grenadeprob = 255;
    if (actor_draws_throws_grenade_at_player_if_possible(c)) {
        c->grenadeprob = gp; G.st.m4Grenades++; t->ownT = 300; say(c, ARK_CALL_NADE);
        printf(TAC ": chr 0x%x throws a grenade at a dug-in Bond (%.0f auth, %s)\n", (u32)(u16)c->chrnum, d, partialCover(c) ? "behind cover" : "standing still");
        return 1;
    }
    c->grenadeprob = gp;
    return 0;
}
/* ---- COMBAT, after M3: 1 = he started an M4 move ---- */
static s32 m4Combat(ChrRecord *c, Tac *t, s32 dt)
{
    (void)dt;
    if (t->act != ARK_TACT_NONE || reacting(c) || c->actiontype == ACT_ANIM) return 0;
    if (!s_testQuiet && m4AlarmRun(c, t)) return 1;
    if (!s_testQuiet && m4Flank(c, t)) return 1;
    if (m4Nade(c, t)) return 1;
    return 0;
}
static void m4Arrive(ChrRecord *c, Tac *t, s32 kind)
{
    f32 bx, by, bz, ax, ay, az, s = sc();
    m4Target(c, t, &bx, &by, &bz); authOf(c, &ax, &ay, &az);
    switch (kind) {
    case ARK_M4_FLANK:
        turnToward(c, bx, bz, PI_F); t->holdT = 240;
        if (t->seeNow) { actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 90; }
        printf(TAC ": chr 0x%x in his flank position (%.0f auth from Bond)\n", (u32)(u16)c->chrnum, distBond(c));
        break;
    case ARK_M4_ALARM: {
        f32 bd = sqrtf((t->m4Px - ax) * (t->m4Px - ax) + (t->m4Pz - az) * (t->m4Pz - az)); s32 p = bd < 90.0f;
        (void)s;
        if (p && !alarmIsActive()) {
            alarmActivate(); G.st.alarmsRaised++; say(c, ARK_CALL_ALARMON);
            printf(TAC ": chr 0x%x sounds the alarm (box %.0f auth off)\n", (u32)(u16)c->chrnum, bd);
            G.radioT = 0; broadcast(c, t, t->lkx, t->lky, t->lkz, ARK_EV_RADIO, "the alarm");
        } else printf(TAC ": chr 0x%x at the alarm: %s (box %.0f auth off, %.0f auth short of his spot)\n", (u32)(u16)c->chrnum, p ? "already on" : "the box is out of reach", bd, distTo(c, t->gx, t->gz));
        break; }
    case ARK_M4_PICK: m4Take(c, t); break;
    default: break;
    }
}
static void m4TickMove(ChrRecord *c, Tac *t, s32 dt)
{
    f32 ax, ay, az;
    s32 tries = t->m4Last == ARK_M4_ALARM ? 3 : 1, win = t->m4Last == ARK_M4_ALARM ? 480 : 60;   /* the alarm run: he keeps at it (3 re-plots) */
    (void)dt;
    authOf(c, &ax, &ay, &az);
    if (!moving(c) && t->actT > 15 && distTo(c, t->gx, t->gz) >= 20.0f && t->m4Retry < tries && t->actT < win && !reacting(c) && c->actiontype != ACT_ANIM) {
        t->m4Retry++;
        if (plotTo(c, t->gx, ay - 22.0f, t->gz, SPEED_RUN)) return;
    }
    if (t->m4Last == ARK_M4_FLANK && t->seeNow && distBond(c) < 90.0f) {   /* ran into Bond on the way: fights from here */
        printf(TAC ": chr 0x%x meets Bond on his flank run (%.0f auth) - fights\n", (u32)(u16)c->chrnum, distBond(c));
        stand(c); endAct(c, t); actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 90;
        return;
    }
    if (distTo(c, t->gx, t->gz) < (t->m4Last == ARK_M4_PICK ? 18.0f : 25.0f) || t->actT > (t->m4Last == ARK_M4_ALARM ? 600 : 420) || (!moving(c) && t->actT > 15 && (t->m4Retry >= tries || t->actT >= win))) {
        s32 k = t->m4Last;
        stand(c); endAct(c, t);
        m4Arrive(c, t, k);
    }
}
/* tests: zone cooldowns off, so each case starts fresh (the officer's chaos window stays) */
static void m4TestCooldowns(void)
{
    s32 z;
    for (z = 0; z < (s32)(sizeof(G4.alarmT) / sizeof(G4.alarmT[0])); z++) { G4.alarmT[z] = 0; G4.backupT[z] = 0; G4.flankT[z] = 0; G4.nadeT[z] = 0; G4.relayT[z] = 0; }
}
/* ---- #39 the relay search ---- */
static void m4Relay(ChrRecord *c, Tac *t)
{
    s32 j, me = slotOf(c), best = -1, k; f32 bd = 1000.0f, ax, ay, az, base, v;
    s32 zn = m4Zone(c);
    if (s_testQuiet || t->relayGen >= 2 || !t->hasLk || !zn) return;
    if (t->relayGen == 0 && G4.relayT[zn] > 0) return;   /* one new hand-on chain per zone per 25 s: a big hunt must still end in COOLING */
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        Tac *u = tacAt(j); ChrRecord *o = &g_ChrSlots[j]; f32 ox, oy, oz, d;
        if (j == me || !u || u->st != ARK_TAC_IDLE || u->relayGen) continue;   /* a guard who already cools down is left alone */
        authOf(o, &ox, &oy, &oz);
        if (fabsf(oy - 22.0f - t->lky) > 200.0f) continue;
        d = sqrtf((ox - t->lkx) * (ox - t->lkx) + (oz - t->lkz) * (oz - t->lkz));
        if (d < bd) { bd = d; best = j; }
    }
    if (best < 0) return;
    authOf(c, &ax, &ay, &az);
    v = sqrtf(t->lkvx * t->lkvx + t->lkvz * t->lkvz);
    base = v > 0.2f ? atan2f(t->lkvx, t->lkvz) + (t->relayGen ? -0.9f : 0.9f) : atan2f(t->lkx - ax, t->lkz - az) + (t->relayGen ? -1.6f : 1.6f);
    for (k = 0; k < 24; k++) {   /* the next area: ahead along his course first, then round the spot */
        f32 a = base + (k & 1 ? -0.45f : 0.45f) * (f32)((k % 8 + 1) / 2), r = k < 8 ? 220.0f : k < 16 ? 150.0f : 300.0f, x = t->lkx + r * sinf(a), z = t->lkz + r * cosf(a), fy = 0;
        Tac *u = tacAt(best);
        if (!tileAt(x, t->lky, z, &fy) || fabsf(fy / sc() - t->lky) > 80.0f) continue;
        u->relayGen = t->relayGen + 1; u->pursued = 1; u->lkvx = u->lkvz = 0.0f;
        u->stimKind = ARK_EV_RADIO; u->stimPrio = arkEnvPrio(ARK_EV_RADIO);
        searchAt(&g_ChrSlots[best], u, x, fy / sc(), z, -1, "relay search");
        if (t->relayGen == 0) G4.relayT[zn] = 1500;
        G.st.relays++; say(c, ARK_CALL_RELAY);
        printf(TAC ": chr 0x%x found nothing - chr 0x%x takes the next area (%.0f auth on, relay %d)\n", (u32)(u16)c->chrnum, (u32)(u16)g_ChrSlots[best].chrnum, r, u->relayGen);
        return;
    }
}
/* ---- #41 scientists: witnesses who run ---- */
static s32 m4IsSci(ChrRecord *c, s32 i)
{
    s32 z;
    if (!c || !c->model || !c->prop || dying(c) || (c->bodynum != BODY_Scientist_1_Male && c->bodynum != BODY_Scientist_2_Female)) return 0;
    if (arkAiIsTac(c) || arkAiMode(c) != ARK_AI_STOCK || roleChr(c)) return 0;
    z = zoneOf(c);
    (void)i;
    return z >= 1 && z <= 3 && !finaleOwnsZone(z);
}
static void m4Sci(void)
{
    s32 i, now = g_GlobalTimer;
    if (!haveBond()) return;
    for (i = 0; i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 bx, by, bz, ax, ay, az, d, gx, gz;
        if (G4.sci[i].num != c->chrnum) { memset(&G4.sci[i], 0, sizeof G4.sci[i]); G4.sci[i].num = c->chrnum; }
        if (G4.sci[i].st == 0 && ((G4.frame + i) % 6) != 0) continue;
        if (!m4IsSci(c, i)) { G4.sci[i].st = 0; continue; }
        bondFeet(&bx, &by, &bz); authOf(c, &ax, &ay, &az);
        if (G4.sci[i].st == 1) {
            if (now - G4.sci[i].t > 420 || (now - G4.sci[i].t > 30 && (!moving(c) || distTo(c, G4.sci[i].gx, G4.sci[i].gz) < 20.0f))) { G4.sci[i].st = 2; G4.sci[i].t = now; }
            continue;
        }
        if (G4.sci[i].st == 2) { if (now - G4.sci[i].t > 1800) G4.sci[i].st = 0; continue; }
        d = distBond(c);
        if (!bondviewGetVisibleToGuardsFlag() || d > 900.0f || fabsf(offAngle(c, bx, bz)) * DEG > 100.0f || !lineToBond(c, 0) || smokeToBond(c)) continue;
        G4.sci[i].st = 1; G4.sci[i].t = now; G.st.witnesses++;
        say(c, ARK_CALL_SCI);
        printf(TAC ": scientist chr 0x%x sees Bond (%.0f auth) - shouts for the guards and runs\n", (u32)(u16)c->chrnum, d);
        if (!s_testQuiet) {
            s32 j, n = 0;
            for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
                ChrRecord *o = &g_ChrSlots[j]; Tac *u = tacAt(j); f32 ox, oy, oz;
                if (!u || u->st == ARK_TAC_COMBAT || u->st == ARK_TAC_SURPRISE) continue;
                authOf(o, &ox, &oy, &oz);
                if (n >= 5) break;   /* a shout carries to a few, not the whole area */
                if (fabsf(oy - ay) > 200.0f || (ox - ax) * (ox - ax) + (oz - az) * (oz - az) > 500.0f * 500.0f) continue;
                if (stim(o, u, ARK_EV_RADIO, bx + (f32)rnd(-40, 40), by, bz + (f32)rnd(-40, 40), "a scientist saw Bond")) n++;
            }
            G.st.witnessWarned += n;
            if (n) printf(TAC ": scientist chr 0x%x warned %d guard(s)\n", (u32)(u16)c->chrnum, n);
        }
        {   /* away from Bond by route (labs: rarely a straight run) */
            s32 k, ok = 0; f32 base = atan2f(ax - bx, az - bz);
            for (k = 0; k < 15 && !ok; k++) {
                f32 a = base + (f32)((k % 5) - 2) * 0.45f, r = k < 5 ? 350.0f : k < 10 ? 250.0f : 170.0f, fy = 0;
                gx = ax + r * sinf(a); gz = az + r * cosf(a);
                if (!tileAt(gx, ay - 22.0f, gz, &fy) || fabsf(fy / sc() - (ay - 22.0f)) > 60.0f) continue;
                ok = plotTo(c, gx, fy / sc(), gz, SPEED_RUN);
            }
            if (ok) { G4.sci[i].gx = gx; G4.sci[i].gz = gz; G.st.sciFlees++; printf(TAC ": scientist chr 0x%x runs %.0f auth away from Bond\n", (u32)(u16)c->chrnum, distTo(c, gx, gz)); }
            else { G4.sci[i].st = 2; printf(TAC ": scientist chr 0x%x has nowhere to run - stays (stock)\n", (u32)(u16)c->chrnum); }
        }
    }
}
s32 portArkTacSciSkip(ChrRecord *c)
{   /* a fleeing witness: his stock script waits until he is clear (max 7 s) */
    s32 i = slotOf(c);
    if (i < 0 || !arkTacM4On() || !arkTacActive()) return 0;
    return G4.sci[i].num == c->chrnum && G4.sci[i].st == 1 && g_GlobalTimer - G4.sci[i].t <= 420;
}
/* ---- aim & rests ---- */
static f32 m4Aim(ChrRecord *c, Tac *t)
{
    f32 m, tr = (f32)(t->trackT > 150 ? 150 : t->trackT), v = 0.0f; s32 r = m4Role(c);
    m = 0.78f + 0.32f * tr / 150.0f;   /* first rounds rough, settled after ~2.5 s of keeping him in view */
    arkEnvBond(&v, NULL, NULL);
    if (v >= STEP_RUN_V) m *= 0.88f;   /* a running target */
    if (r == ARK_ROLE_ELITE) m *= 1.12f; else if (r == ARK_ROLE_OFFICER) m *= 1.05f;
    if (m4Chaos(m4Zone(c))) m *= 0.85f;
    return m;
}
static void m4BurstRest(ChrRecord *c, Tac *t)
{
    if (t->cfT > 0) { t->pauseT = rnd(6, 12); return; }
    if (m4Role(c) == ARK_ROLE_ELITE) t->pauseT = t->pauseT * 3 / 4;
}
static void m4Info(const ChrRecord *c, const Tac *t, ArkTacChrInfo *o)
{
    o->role = m4Role(c); o->m4Moves = t->m4Moves; o->m4Last = t->m4Last; o->flanks = t->flanks; o->cfGiven = t->cfGiven; o->cfT = t->cfT;
    o->cfRounds = t->cfRounds; o->idleAct = t->idleAct; o->routines = t->routines; o->chats = t->chats; o->pickups = t->pickups;
    o->trackT = t->trackT; o->relayGen = t->relayGen; o->marksRecv = t->marksRecv; o->backupRecv = t->backupRecv; o->armed = chrItem(c) >= 0;
}
/* ---- tests ---- */
void arkTacTestIdle(s32 on) { s_testIdle = on; }
s32 arkTacTestDisarm(ChrRecord *c)
{
    s32 h, n = 0;
    if (!c || !c->prop || dying(c)) return 0;
    for (h = 0; h < 2; h++) {
        PropRecord *p = c->weapons_held[h];
        if (!p || !p->obj) continue;
        p->obj->flags &= ~PROPFLAG_AIUNDROPPABLE;
        propobjSetDropped(p, 1);
        n++;
    }
    if (n) c->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
    printf(TAC ": TEST: chr 0x%x lets go of %d gun(s)\n", (u32)(u16)c->chrnum, n);
    return n;
}
f32 arkTacTestAccuracy(ChrRecord *c) { return portArkTacAccuracy(c); }
s32 arkTacTestLeader(s32 zone) { return (zone >= 1 && zone <= 3) ? G4.leader[zone] : -1; }
s32 arkTacTestScientist(s32 slot) { return (slot >= 0 && slot < TSLOTS && g_ChrSlots && slot < g_NumChrSlots) ? m4IsSci(&g_ChrSlots[slot], slot) : 0; }
s32 arkTacTestSciState(s32 slot) { return (slot >= 0 && slot < TSLOTS) ? G4.sci[slot].st : 0; }
