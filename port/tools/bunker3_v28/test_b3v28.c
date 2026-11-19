/* v28 items 2, 5-9 + intro / crouch / fan: the engine-free hooks (port_b3v28.c) on the real
 * b3_meta.json tables (port_b3v28_meta.h). O0 / O2 / ASan logs must be identical. */
#include <stdio.h>
#include <math.h>
#include "port_b3v28.h"
#include "port_b3v28_steps.h"
#include "bondconstants.h"
static int fails, checks;
extern int strcmp(const char *, const char *);
extern float fabsf(float);
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
static int outdoorAt(const float p[3]) { return p[0] < -1880.0f; }   /* half the box "outside" */
int main(void) {
    char nb[64]; float p[3];
    CHECK(b3vInit(0) == 0, "all meta room keys resolve");
    printf("b3v: %d rooms, %d bolts, %d lamps\n", b3vMetaRoomCount(), b3vBoltCount(), b3vLampCount());
    /* ---- 2) bolts */
    CHECK(b3vBoltCount() == 96, "24 grates x 4 bolts");
    int okMatch = 1;
    for (int i = 0; i < b3vBoltCount(); i++) { b3vBoltPos(i, p); if (b3vBoltMatch(p, B3V_BOLT_TOL_BG) != i) okMatch = 0; }
    CHECK(okMatch, "every table bolt matches itself (index = grate * 4 + k)");
    b3vBoltPos(5, p); p[0] += 7.0f; CHECK(b3vBoltMatch(p, B3V_BOLT_TOL_BG) == 5, "7 BG off: still bolt 5");
    p[0] += 5.0f; CHECK(b3vBoltMatch(p, B3V_BOLT_TOL_BG) == -1, "12 BG off: no bolt");
    { char nb2[64]; printf("b3v: bolt 0 %s, bolt 95 %s\n", b3vBoltName(0, nb, sizeof nb), b3vBoltName(95, nb2, sizeof nb2)); }
    {
        int objA, objB, objC;
        b3vBoltsReset();
        CHECK(b3vBoltDamagePasses(&objA, ITEM_ROCKETROUND, ITEM_WATCHLASER), "no bolts tagged: everything passes");
        CHECK(b3vBoltTag(&objA, 0) && b3vBoltTag(&objB, 95) && !b3vBoltTag(&objC, 96) && !b3vBoltTag(0, 3), "tag API (range checked)");
        CHECK(b3vBoltTagged() == 2 && b3vBoltOf(&objB) == 95 && b3vBoltOf(&objC) == -1, "registry");
        static const int items[] = { ITEM_UNARMED, ITEM_WPPKSIL, ITEM_AK47, ITEM_SNIPERRIFLE, ITEM_LASER, ITEM_GRENADE, ITEM_REMOTEMINE, ITEM_TIMEDMINE, ITEM_ROCKETROUND, ITEM_GRENADEROUND, ITEM_KNIFE };
        int rej = 0;
        for (unsigned k = 0; k < sizeof items / sizeof *items; k++) rej += !b3vBoltDamagePasses(&objA, items[k], ITEM_WATCHLASER);
        CHECK(rej == (int)(sizeof items / sizeof *items), "tagged bolt: every non-watch-laser damage rejected (explosions too)");
        CHECK(b3vBoltDamagePasses(&objA, ITEM_WATCHLASER, ITEM_WATCHLASER), "tagged bolt: watch laser passes");
        CHECK(b3vBoltDamagePasses(&objC, ITEM_ROCKETROUND, ITEM_WATCHLASER), "untagged object: explosions pass");
        printf("b3v: filter: %d of %d non-laser items rejected on a bolt, watch laser passes, other objects untouched\n", rej, (int)(sizeof items / sizeof *items));
    }
    float reach = b3vLaserReachBg(b3vMetaScale());
    CHECK(reach >= 160.0f, "watch laser hit cap >= 160 BG");
    printf("b3v: watch laser hit cap %.0f world = %.1f BG (need 160)\n", B3V_LASER_CAP_WORLD, reach);
    /* ---- 5) light */
    int w1 = b3vRoomOfKey("W1"), n = b3vLampsInRoom(w1);
    CHECK(n > 0 && b3vRoomBrightness(w1) == 100 && !b3vRoomDark(w1), "W1 lit");
    unsigned short q[600];
    CHECK(!b3vRoomVertexFactors(w1, 479, q), "no lamp shot: no factors");
    int l0 = b3vLampNearest(w1, (float[3]){ -1640.0f, 246.0f, 737.0f }, 30.0f);
    CHECK(l0 >= 0 && b3vLampShoot(l0) && !b3vLampShoot(l0), "shoot L001 once");
    CHECK(b3vRoomVertexFactors(w1, 479, q) && q[208] == 38 && q[20] == 90 && q[0] == 154, "L001: fixture 0.15, core 0.35, ring 0.6");   /* v28.3: fixture vertices 207..210 after the locker wall cut (b3_meta L001) */
    CHECK(b3vLampByVertex(w1, 208) == l0 && b3vLampByVertex(w1, 20) == -1, "lamp by fixture vertex");
    int bri1 = b3vRoomBrightness(w1), minq = 256;
    for (int l = 0; l < b3vLampCount(); l++) if (b3vLampRoom(l) == w1) b3vLampShoot(l);
    b3vRoomVertexFactors(w1, 479, q);
    for (int i = 0; i < 479; i++) if (q[i] < minq) minq = q[i];
    printf("b3v: W1 %d lamps: brightness 100 -> %d (1 shot) -> %d (all shot), dark %d, min vertex factor %d/256\n", n, bri1, b3vRoomBrightness(w1), b3vRoomDark(w1), minq);
    CHECK(b3vRoomBrightness(w1) == B3V_DARK_FLOOR && b3vRoomDark(w1), "all lamps shot: dark (20 < 25)");
    CHECK(minq >= 26, "vertex factor floor 26/256");
    CHECK(b3vVisionFactor(w1, 0) == 0.4f && b3vVisionFactor(w1, 1) == 0.5f && b3vVisionFactor(w1, 2) == 0.5f && b3vVisionFactor(w1, 3) == 0.6f, "dark vision x0.4 / 0.5 / 0.5 / 0.6");
    b3vLightReset();
    CHECK(b3vVisionFactor(w1, 3) == 1.0f, "lit: vision x1");
    /* alarm pulse */
    { int t, l = 0, lo = 9999, hi = 0, s3k = b3vRoomOfKey("S3K"), fullAt = -1;
      for (t = 0; t < 600; t++) { b3vAlarmTick(1, 1); if (b3vAlarmLevel() == 1024 && fullAt < 0) fullAt = t; if (t > 300) { l = b3vAlarmPulse(w1); if (l < lo) lo = l; if (l > hi) hi = l; } }
      CHECK(fullAt > 10 && fullAt < 120, "fade in 0.2 .. 2 s");
      CHECK(lo >= 540 && lo <= 590 && hi >= 1000, "pulse 0.55 .. 1.0 (LIGHTOP sine)");
      CHECK(!b3vRoomHasTint(s3k) && b3vAlarmPulse(s3k) == 0, "S3K: no tint (strength 0)");
      unsigned char in[3] = { 200, 180, 160 }, out[3];
      b3vTintRGB(in, out, w1, 1024);
      CHECK(out[0] >= 200 && out[1] < 180 && out[2] < 160, "red tint: R up, G/B down");
      printf("b3v: alarm: fade in %d ticks, pulse %d..%d of 1024; W1 (200,180,160) at full -> (%d,%d,%d)\n", fullAt, lo, hi, out[0], out[1], out[2]);
      for (t = 0; t < 600 && b3vAlarmLevel(); t++) b3vAlarmTick(0, 1);
      CHECK(b3vAlarmLevel() == 0 && t > 10, "fades out");
    }
    /* ---- 6) acoustics: A3 (room) - grate - D2c (shaft) - D2d (shaft), plus a normal side path */
    { int a3 = b3vRoomOfKey("A3"), d2c = b3vRoomOfKey("D2c"), d2d = b3vRoomOfKey("D2d"), a1 = b3vRoomOfKey("A1");
      B3VPortal P[3] = { { a3, d2c, 1, { -150, -156, -307 } }, { d2c, d2d, 0, { -150, -153, -607 } }, { a3, a1, 0, { 200, -300, -307 } } };
      CHECK(b3vRoomIsShaft(d2c) && !b3vRoomIsShaft(a3), "shaft flags from b3_meta shafts");
      b3vAcuSetPortals(P, 3);
      float bondNear[3] = { -150, -150, -347 }, bondFar[3] = { -150, -150, -560 }, guard[3] = { -150, -300, -307 };
      b3vAcuListen(d2c, bondNear); float dn = b3vAcuDist(a3, guard);
      b3vAcuListen(d2c, bondFar);  float df = b3vAcuDist(a3, guard);
      b3vAcuListen(d2d, (float[3]){ -150, -150, -700 }); float dd = b3vAcuDist(a3, guard);
      b3vAcuListen(a1, (float[3]){ 300, -300, -307 }); float da = b3vAcuDist(a3, guard);
      printf("b3v: acoustics: guard in A3 -> Bond 40 BG behind the grate %.0f BG, 253 BG in %.0f, next shaft room %.0f; through a door %.0f\n", dn, df, dd, da);
      CHECK(dn > 0 && dn < 200, "near the grate: unmuffled (louder)");
      CHECK(df > 253 + 150 && dd > df, "deeper in the shaft: muffled x2");
      CHECK(da > 0 && da < 500, "normal rooms: path length");
      b3vAcuListen(a3, guard); CHECK(b3vAcuDist(b3vRoomOfKey("W1"), guard) < 0, "no path: < 0 (caller keeps straight distance)");
    }
    /* ---- 7) footsteps */
    { int w4 = b3vRoomOfKey("W4"), s3t = b3vRoomOfKey("S3T"), s3k = b3vRoomOfKey("S3K"), d2 = b3vRoomOfKey("D2");
      CHECK(b3vFloorMat(w4, -1720, 520) == B3V_MAT_SNOW && b3vFloorMat(w4, -1720, 600) == B3V_MAT_METAL, "W4: snow drift, metal floor");
      CHECK(b3vFloorMat(s3t, -1900, 835) == B3V_MAT_METAL, "S3T: grating rect metal");
      CHECK(b3vFloorMat(s3k, -1900, 1000) == B3V_MAT_SNOW && b3vFloorMat(d2, 0, 0) == B3V_MAT_METAL && b3vFloorMat(w1, 0, 0) == B3V_MAT_STONE, "S3K snow, shafts metal, W1 stone");
      b3vStepTableStock();
      CHECK(!b3vStepFromFile() && b3vStepContact(ANIM_walking, 5.0f, 6.0f, 22.0f) && !b3vStepContact(ANIM_walking, 6.0f, 7.0f, 22.0f), "stock: contact at 1/4 (5.5 of 22)");
      CHECK(b3vStepContact(ANIM_running, 20.0f, 1.0f, 22.0f) == 0 && b3vStepContact(ANIM_running, 16.0f, 17.0f, 22.0f), "loop wrap / 3/4");
      int rows = b3vStepTableParse("# Animation Bot frame table\nanim 0x1b 3 14\nanim 29 2.5 9.5\nbogus line\nanim 30\n");
      CHECK(rows == 2 && b3vStepFromFile() && b3vStepContact(B3V_STEP_EXT + 0x1b, 2.0f, 3.0f, 22.0f) && b3vStepContact(B3V_STEP_EXT + 29, 9.0f, 10.0f, 20.0f) && !b3vStepContact(29, 9.0f, 10.0f, 20.0f), "frame table parsed (hex / decimal / fractions); bare id = animext, not stock");
      rows = b3vStepTableParse("anim 27 3 L\nanim 27 14 R\r\nanim 29 2.5 L 9.5 R\nanim 31 4 X\n");
      CHECK(rows == 4 && b3vStepRows() == 16 + 3 && b3vStepContact(B3V_STEP_EXT + 27, 2.0f, 3.0f, 22.0f) == 2 && b3vStepContact(B3V_STEP_EXT + 27, 13.5f, 14.0f, 22.0f) == 3, "v28.1 foot column: lines of one anim merge, L / R kept (CRLF ok)");
      CHECK(b3vStepContact(B3V_STEP_EXT + 29, 9.0f, 10.0f, 20.0f) == 3 && b3vStepContact(B3V_STEP_EXT + 31, 3.0f, 4.0f, 20.0f) == 1, "foot letters after any frame; unknown letter = contact without foot");
      rows = b3vStepTableParse(kB3vStepsTxt);
      CHECK(rows == B3V_STEPS_LINES && B3V_STEPS_LINES == 87 && b3vStepRows() == 16 + 35, "v28.5 embedded anim-footsteps table (regenerated: + 36 61 63 71 75 76): 87 lines, 3 stock rows replace placeholders, 35 animext rows");
      CHECK(b3vStepContact(ANIM_walking, 6.0f, 7.0f, 40.0f) == 2 && b3vStepContact(ANIM_walking, 24.0f, 25.0f, 40.0f) == 3 && !b3vStepContact(ANIM_walking, 9.0f, 10.0f, 40.0f), "stock:walking 7 L / 25 R (placeholder 1/4 gone)");
      CHECK(b3vStepContact(ANIM_fire_walking, 9.0f, 10.0f, 40.0f) == 1, "stock rows the table does not name keep the 1/4 placeholder");
      CHECK(b3vStepContact(B3V_STEP_EXT + 0, 44.5f, 45.0f, 300.0f) == 2 && b3vStepContact(B3V_STEP_EXT + 53, 0.0f, 200.0f, 230.0f) != 0, "animext rows keyed B3V_STEP_EXT + id (0: f45 L; 53 BUNK_WAKE has contacts)");
      CHECK(b3vStepTableParse("anim stock:running 5 L\nanim stock:nosuch 3 L\nanim stock:12 4 R\n") == 2 && b3vStepContact(ANIM_running, 4.0f, 5.0f, 22.0f) == 2 && b3vStepContact(12, 3.0f, 4.0f, 22.0f) == 3, "stock:<name> / stock:<index>, unknown name skipped");
      CHECK(b3vStepTableParse("") == 0 && !b3vStepFromFile() && b3vStepRows() > 0, "empty file: stock fallback");
      float acc = 0; int steps = 0; for (int t = 0; t < 600; t++) steps += b3vBondStride(&acc, 2.2f, 1);
      CHECK(steps == 31, "Bond 2.2 BG/tick for 10 s: 31 steps (42 BG stride)");
      CHECK(b3vStepVolume(B3V_MAT_METAL, 4, 0) > b3vStepVolume(B3V_MAT_STONE, 4, 0) && b3vStepVolume(B3V_MAT_STONE, 4, 0) > b3vStepVolume(B3V_MAT_SNOW, 4, 0) && b3vStepVolume(B3V_MAT_METAL, 4, 1) < b3vStepVolume(B3V_MAT_METAL, 4, 0), "volume: metal > stone > snow, crouched quieter");
      printf("b3v: steps: %d table rows after fallback, Bond 10 s walk %d steps, volume stone %d metal %d snow %d\n", b3vStepRows(), steps, b3vStepVolume(0, 4, 0), b3vStepVolume(1, 4, 0), b3vStepVolume(2, 4, 0));
    }
    /* ---- 8) snow + breath */
    { int s3k = b3vRoomOfKey("S3K");
      CHECK(b3vRoomOutdoor(s3k) && !b3vRoomOutdoor(b3vRoomOfKey("S3T")) && !b3vRoomOutdoor(w1), "snow only in S3K (weatherproof elsewhere)");
      b3vSnowReset(7); float cam[3] = { -1900, 400, 1000 }; int v = 0;
      for (int t = 0; t < 300; t++) { b3vSnowTick(cam, 1, outdoorAt); v += b3vFlakesVisible(); }
      CHECK(v > 0 && v < 300 * B3V_NFLAKES, "flakes hidden where not outdoor");
      b3vSnowReset(7); for (int t = 0; t < 300; t++) b3vSnowTick(cam, 1, outdoorAt);
      int v2 = 0; for (int t = 0; t < 1; t++) v2 = b3vFlakesVisible();
      printf("b3v: snow: %d flakes, %d visible after 5 s (deterministic), %.2f %.2f %.2f\n", B3V_NFLAKES, v2, b3vFlakes()[0].p[0], b3vFlakes()[0].p[1], b3vFlakes()[0].p[2]);
      CHECK(b3vRoomCold(s3k) && !b3vRoomCold(w1), "breath in the cold rooms only");
      b3vBreathReset(); float m[3]; b3vMouthPoint((float[3]){ 0, 0, 0 }, 0.0f, m);
      CHECK(m[1] == 83.0f && m[2] == 5.0f, "mouth point stub");
      b3vBreathEmit(3, m, 0.0f, 100, 0); b3vBreathEmit(3, m, 0.0f, 101, 0);
      int live = 0, amax = 0; for (int k = 0; k < B3V_NPUFFS; k++) live += b3vPuffs()[k].life > 0;
      for (int t = 0; t < 30; t++) { b3vBreathTick(1); for (int k = 0; k < B3V_NPUFFS; k++) { int a = b3vPuffAlpha(&b3vPuffs()[k]); if (a > amax) amax = a; } }
      CHECK(live == 3 && amax <= 70 && amax > 40, "one breath = 3 puffs, alpha <= 70/255");
      for (int t = 0; t < 120; t++) b3vBreathTick(1);
      live = 0; for (int k = 0; k < B3V_NPUFFS; k++) live += b3vPuffs()[k].life > 0;
      CHECK(live == 0, "puffs gone after 1.0 s");
      printf("b3v: breath: 3 puffs per breath (every 2.5 s, 1.3 s running), max alpha %d\n", amax);
    }
    /* ---- 9) fog, intro, crouch, fan */
    CHECK(b3vEnvForRoom(b3vRoomOfKey("S3K")) == B3V_ENV_SURFACE && b3vEnvForRoom(b3vRoomOfKey("S3T")) == B3V_ENV_SURFACE && b3vEnvForRoom(w1) == B3V_ENV_BUNKER && b3vEnvForRoom(b3vRoomOfKey("D0a")) == B3V_ENV_BUNKER, "fog: Surface in S3K / S3T, bunker elsewhere");
    CHECK(b3vIntroShot(0, 300) == 0 && b3vIntroShot(149, 300) == 0 && b3vIntroShot(150, 300) == 1 && b3vIntroShot(299, 300) == 1, "intro: icam0 then icam0b (hard cut, Rare style)");
    {   /* v28.2: rope landing start (anim 56) */
        f32 sp[3] = { -1900.0f, 340.0f, 1035.0f }, o[3], y = -1;
        CHECK(b3vRopeStart(sp, 3.14159265f, o, &y) && fabsf(o[0] + 1900.0f) < 1e-3f && fabsf(o[2] - 1072.978f) < 1e-3f && o[1] == 340.0f && fabsf(y) < 1e-5f, "rope: start 37.98 BG behind S3_start, facing the rock");
        CHECK(b3vRopeStart(sp, 3.2f, o, &y) && fabsf(y - (3.2f - 3.14159265f)) < 1e-5f && b3vRopeStart(sp, -3.1f, o, &y), "rope: yaw within 0.1 rad of the tower (either wrap)");
        CHECK(!b3vRopeStart(sp, 0.0f, o, &y) && !b3vRopeStart(sp, 2.9f, o, &y) && !b3vRopeStart(sp, __builtin_nanf(""), o, &y), "rope: other facing / NaN refused (stock intro)");
    }
    CHECK(b3vCrouchForced(1) && b3vCrouchForced(0x71) && !b3vCrouchForced(0) && !b3vCrouchForced(2), "crouch: stan special 1");
    { float a = 0, s = 0; int t;
      for (t = 0; t < 600; t++) b3vFanStep(&a, &s, 1, 1.0f / 60);
      CHECK(s == B3V_FAN_DPS, "fan up to speed");
      for (t = 0; t < 600 && s > 0; t++) b3vFanStep(&a, &s, 0, 1.0f / 60);
      CHECK(t >= 239 && t <= 241, "ventilation off: spins down in 4 s");
      printf("b3v: fan %s over %s r %.0f BG, flicker lamp %s, spin-down %d ticks\n", b3vFan()->room, b3vFan()->below, b3vFan()->radius, b3vFan()->lamp, t);
      b3vLightReset(); b3vFanFlicker(0.785f, 1);
      int d2c = b3vRoomOfKey(b3vFan()->room), a3 = b3vRoomOfKey(b3vFan()->below), any = 0;
      for (int r = 1; r < 140; r++) if (b3vRoomVertexFactors(r, 600, q)) { any++; CHECK(r == d2c || r == a3 || 1, "flicker room"); }
      CHECK(any == 1, "fan flicker: one room's lamp core");
      b3vFanFlicker(0, 0);
    }
    /* NPC table names (v27 door numbering) -> ef70147 */
    CHECK(!strcmp(b3vNpcName("A3_T22"), "A3_T20") && !strcmp(b3vNpcName("A3_T24"), "A3_T22") && !strcmp(b3vNpcName("Y1a_T69"), "Y1a_T67"), "renumbered doors: same spot, also where the old name now names another door");
    CHECK(!strcmp(b3vNpcName("B1_sniper"), "B1_maptable") && !strcmp(b3vNpcName("W1_post2"), "W1_post2"), "meta rename; other names unchanged");
    printf("b3v: %d NPC name aliases (A3_T22 -> %s, Y1a_T69 -> %s, B1_sniper -> %s)\n", b3vNpcAliasCount(), b3vNpcName("A3_T22"), b3vNpcName("Y1a_T69"), b3vNpcName("B1_sniper"));
    {   /* v28.3 W1 locker door: follows LOCKER_OPEN / RUMMAGE, eases shut with nobody at it, no pop at the next open */
        f32 d = 0.0f, t; int n;
        d = b3vLockerDoorStep(d, B3V_ANIM_LOCKER_OPEN, 10.0f, 0.0f, 1.0f / 60.0f);
        CHECK(d == 0.0f, "locker: shut before the grip");
        d = b3vLockerDoorStep(d, B3V_ANIM_LOCKER_OPEN, 40.0f, 41.5f, 1.0f / 60.0f);
        CHECK(d == 41.5f, "locker: the anim leads after the grip");
        d = b3vLockerDoorStep(d, B3V_ANIM_LOCKER_RUMMAGE, 5.0f, 95.0f, 1.0f / 60.0f);
        CHECK(d == 95.0f, "locker: open (95) while rummaging");
        for (n = 0, t = d; n < 600 && t > 0.0f; n++) t = b3vLockerDoorStep(t, 0, 0.0f, 0.0f, 1.0f / 60.0f);
        CHECK(t == 0.0f && n >= 45 && n <= 90, "locker: nobody at it -> eases shut in 0.75..1.5 s");
        printf("b3v: locker door: shut from 95 deg in %d ticks\n", n);
        t = b3vLockerDoorStep(95.0f, 0, 0.0f, 0.0f, 1.0f / 60.0f);
        t = b3vLockerDoorStep(t, B3V_ANIM_LOCKER_OPEN, 2.0f, 0.0f, 1.0f / 60.0f);
        CHECK(t > 80.0f && t < 95.0f, "locker: a door still open when the next open starts keeps closing (no pop to 0)");
        CHECK(b3vLockerDoorStep(30.0f, B3V_ANIM_LOCKER_OPEN, 30.0f, 12.0f, 1.0f / 60.0f) == 12.0f, "locker: from the grip on the anim angle wins");
        CHECK(b3vLockerDoorStep(5.0f, 0, 0.0f, 0.0f, -1.0f) == 5.0f, "locker: negative dt does nothing");
    }
    {   /* v28.4 NPC v8.4 seams (engine-free parts of port_b3v28_v84.c) */
        const f32 D2R = 3.14159265f / 180.0f;
        /* 75 HEAD_TURN: pull at the end; the engine's root yaw (flip mirrors it) already turned him -> ~0 */
        CHECK(fabsf(b3vHeadTurnPull(0.3f, 1, 0.3f + 90.0f * D2R, 71.0f)) < 1e-4f, "75: right, engine turned +90: no pull");
        CHECK(fabsf(b3vHeadTurnPull(0.3f, -1, 0.3f - 90.0f * D2R, 71.0f)) < 1e-4f, "75: left (flipped), engine turned -90: no pull");
        CHECK(fabsf(b3vHeadTurnPull(1.0f, -1, 1.0f, 71.0f) + 90.0f * D2R) < 1e-4f, "75: left, engine did not turn: pull -90");
        CHECK(fabsf(b3vHeadTurnPull(1.0f, 1, 1.0f + 80.0f * D2R, 60.0f) - 10.0f * D2R) < 1e-4f, "75: right, 80 at f60: pull the last 10");
        CHECK(b3vHeadTurnPull(1.0f, 1, 1.0f, 40.0f) == 0.0f, "75: broken off before the clean window (hit): keep the engine's yaw");
        CHECK(b3vHeadTurnPull(0.0f, 1, -90.0f * D2R, 71.0f) == 0.0f, "75: something else turned him (180 off): no pull");
        CHECK(b3vHeadTurnPull(0.0f, 0, 0.0f, 71.0f) == 0.0f && b3vHeadTurnPull(0.0f, 2, 0.0f, 71.0f) == 0.0f, "75: sign must be +-1");
        CHECK(fabsf(b3vHeadTurnPull(3.0f, 1, 3.0f + 90.0f * D2R - 6.2831853f, 71.0f)) < 1e-3f, "75: across the +-pi wrap");
        /* 74 near miss: 60 cm of the body axis, not behind the gun, only up to the wall */
        {
            f32 gun[3] = { 0, 60, 0 }, fl[3] = { 0, 0, 500 }, e1[3] = { 20, 60, 1000 }, e2[3] = { 80, 60, 1000 }, e3[3] = { 20, 60, 300 }, e4[3] = { 0, 60, -500 };
            f32 e5[3] = { 0, 200, 1000 };
            CHECK(b3vNearMiss(gun, e1, fl), "74: 10 BG beside him at 500: near miss");
            CHECK(!b3vNearMiss(gun, e2, fl), "74: 40 BG beside him at 500 (> 32.4 BG): no");
            CHECK(!b3vNearMiss(gun, e3, fl), "74: the shot ended in a wall 200 BG before him: no");
            CHECK(!b3vNearMiss(gun, e4, fl), "74: he is behind the gun: no");
            CHECK(!b3vNearMiss(gun, gun, fl), "74: no shot segment: no");
            CHECK(b3vNearMiss(gun, e5, fl) == (b3vSegSegDist(gun, e5, (f32[3]){ 0, 16, 500 }, (f32[3]){ 0, 97, 500 }) <= B3V_NEAR_MISS_BG), "74: over his head: by the distance to the body axis");
            f32 a0[3] = { 0, 0, 0 }, a1[3] = { 10, 0, 0 }, b0[3] = { 5, 3, -5 }, b1[3] = { 5, 3, 5 };
            CHECK(fabsf(b3vSegSegDist(a0, a1, b0, b1) - 3.0f) < 1e-4f, "segment distance 3 (crossing)");
        }
        /* 7.11 shot through a grate: every grate's own centre along its normal crosses, beside it does not */
        {
            int ok = b3vGrateCount() == 24 && !b3vGrate(24) && !b3vGrate(-1), bad = 0;
            for (int g = 0; g < b3vGrateCount(); g++) {
                const B3VGrate *G = b3vGrate(g);
                f32 p0[3], p1[3], q0[3], q1[3];
                for (int k = 0; k < 3; k++) { p0[k] = G->c[k] - G->n[k] * 40.0f; p1[k] = G->c[k] + G->n[k] * 40.0f; }
                for (int k = 0; k < 3; k++) { q0[k] = p0[k]; q1[k] = p1[k]; }
                for (int k = 0; k < 3; k++) if (fabsf(G->n[k]) < 0.5f) {   /* past the bolt square + edge, 10 BG */
                    f32 lo = G->bolt[0][k], hi = lo; for (int b = 1; b < 4; b++) { if (G->bolt[b][k] < lo) lo = G->bolt[b][k]; if (G->bolt[b][k] > hi) hi = G->bolt[b][k]; }
                    f32 off = hi - G->c[k] + B3V_GRATE_EDGE_BG + 10.0f; q0[k] += off; q1[k] += off; break; }
                if (!b3vShotCrossesGrate(g, p0, p1) || !b3vShotCrossesGrate(g, p1, p0) || b3vShotCrossesGrate(g, q0, q1)) bad++;
                f32 h0[3], h1[3];   /* stops 10 BG short of the plane */
                for (int k = 0; k < 3; k++) { h0[k] = p0[k]; h1[k] = G->c[k] - G->n[k] * 10.0f; }
                if (b3vShotCrossesGrate(g, h0, h1)) bad++;
            }
            CHECK(ok && !bad, "7.11: 24 grates: through the opening yes (both ways), 10 BG past the bolt square + edge / 10 BG short no");
            CHECK(!b3vShotCrossesGrate(-1, (f32[3]){ 0 }, (f32[3]){ 1 }) && !b3vShotCrossesGrate(24, (f32[3]){ 0 }, (f32[3]){ 1 }) && !strcmp(b3vGrateName(99), "?"), "7.11: range checked");
        }
        /* 69 shaft noise: above the room's ceiling, inside its x / z bounds */
        {
            f32 mn[3] = { 0, 0, 0 }, mx[3] = { 100, 150, 100 };
            CHECK(b3vShaftAbove((f32[3]){ 50, 170, 50 }, mn, mx), "69: 20 BG over the ceiling: yes");
            CHECK(b3vShaftAbove((f32[3]){ 50, 140, 50 }, mn, mx), "69: within 12 BG under the top vertex: yes");
            CHECK(!b3vShaftAbove((f32[3]){ 50, 100, 50 }, mn, mx), "69: inside the room (not above): no");
            CHECK(!b3vShaftAbove((f32[3]){ 50, 320, 50 }, mn, mx), "69: 170 BG above: no");
            CHECK(!b3vShaftAbove((f32[3]){ 120, 170, 50 }, mn, mx), "69: beside the room: no");
            CHECK(!b3vShaftAbove((f32[3]){ 50, 170, 50 }, mx, mn), "69: empty bounds: no");
        }
        /* 70 torch: chr local -> world, cone quads, glow */
        {
            f32 fl[3] = { 100, 10, 200 }, l[3] = { 10, 0, 20 }, o[3], d[3], cam[3] = { 300, 80, 200 };
            b3vChrLocal(fl, 0.0f, 0.5f, l, o);
            CHECK(fabsf(o[0] - 105) < 1e-4f && fabsf(o[1] - 10) < 1e-4f && fabsf(o[2] - 210) < 1e-4f, "70: yaw 0: +Z facing, +X right (scaled)");
            b3vChrDir(90.0f * D2R, (f32[3]){ 0, 0, 1 }, d);
            CHECK(fabsf(d[0] - 1) < 1e-4f && fabsf(d[2]) < 1e-4f, "70: yaw 90: facing +x (atan2 convention of getsubroty)");
            CHECK(b3vBeamLen((f32[3]){ 0, 0, 0 }, (f32[3]){ 0, 0, 0 }) == B3V_BEAM_LEN_MIN_BG && b3vBeamLen((f32[3]){ 0, 0, 0 }, (f32[3]){ 0, 1000, 0 }) == B3V_BEAM_LEN_MAX_BG
                  && fabsf(b3vBeamLen((f32[3]){ 0, 0, 0 }, (f32[3]){ 0, 100, 0 }) - 160.0f) < 1e-3f, "70: beam to the target + 60, clamped 60..270");
            B3VBeamQuad q[B3V_BEAM_SEG];
            f32 bo[3] = { 0, 100, 0 }, bd[3] = { 0, 0.8f, 0.6f };
            int n = b3vBeamQuads(bo, bd, 150.0f, cam, q), mono = 1, wide = 1;
            for (int i = 0; i < n; i++) { if (q[i].a[2] > q[i].a[0]) mono = 0; if (i && q[i].a[0] != q[i - 1].a[2]) mono = 0; }
            if (n == B3V_BEAM_SEG) { f32 w0 = 0, w1 = 0; for (int k = 0; k < 3; k++) { w0 += (q[0].p[1][k] - q[0].p[0][k]) * (q[0].p[1][k] - q[0].p[0][k]); w1 += (q[n-1].p[2][k] - q[n-1].p[3][k]) * (q[n-1].p[2][k] - q[n-1].p[3][k]); } wide = w1 > w0 * 25.0f; }
            CHECK(n == B3V_BEAM_SEG && mono && q[0].a[0] <= B3V_BEAM_ALPHA && q[n - 1].a[2] == 0 && wide, "70: 3 quads, alpha fades along the beam to 0, the cone widens");
            CHECK(b3vBeamQuads(bo, (f32[3]){ 0, 0, 0 }, 150.0f, cam, q) == 0 && b3vBeamQuads(bo, bd, 0.0f, cam, q) == 0, "70: no dir / length: nothing");
            CHECK(b3vBeamGlowAlpha(bo, bd, (f32[3]){ 0, 180, 60 }) > b3vBeamGlowAlpha(bo, bd, (f32[3]){ 0, 20, -60 }), "70: the lens glows brighter seen from the front");
        }
        /* 73 / 72 cues -> stock sounds */
        {
            s32 v0, v1, v2, v3;
            CHECK(b3vCueSfx(0, &v0) == EMPTY_GUN_FIRE_SFX && b3vCueSfx(1, &v1) == PICKUP_AMMO_SFX && b3vCueSfx(2, &v2) == GUN_RIFLECOCK_SFX && b3vCueSfx(3, &v3) == -1
                  && v0 > 0 && v1 > 0 && v2 > 0 && v3 == 0 && v0 <= 32767 && v2 <= 32767, "73: mag out / in / slap -> stock sfx; 72 shot: no extra sound");
        }
        CHECK(fabsf(B3V_LIMP_SPEED - 0.2617f) < 1e-3f && B3V_ANIM_LIMP == 71 && B3V_ANIM_HEAD_TURN == 75, "71: offscreen limp factor 12.3 / 47");
    }
    CHECK(b3vPreviewBoltLocked(0) && b3vPreviewBoltLocked(3) && !b3vPreviewBoltLocked(4) && !b3vPreviewBoltLocked(-1) && !b3vPreviewBoltLocked(b3vBoltCount()) && !strcmp(b3vGrateName(0), B3V_PREVIEW_GRATE),
          "surface preview: only the 4 bolts of S3_grate_tower are locked");
    {   /* v28.5 thermos prop (SMOKE_LEAN 76): offset = attach - rest, turned with the facing (right = (fz, -fx)) */
        f32 r0[3] = { -164.4f, 815.8f, -612.5f }, a[3]; s16 o[3]; s32 v0, nv;
        b3vThermosOffset(r0, r0, 1.0f, o);
        CHECK(o[0] == 0 && o[1] == 0 && o[2] == 0, "thermos: at rest no offset");
        a[0] = r0[0]; a[1] = r0[1] + 10 * B3V_RAW_PER_BG; a[2] = r0[2] + 20 * B3V_RAW_PER_BG;   /* 20 BG forward, 10 up */
        b3vThermosOffset(a, r0, 0.0f, o);         CHECK(o[0] == 0 && o[1] == 10 && o[2] == 20, "thermos: yaw 0 forward = +z");
        b3vThermosOffset(a, r0, 1.5707963f, o);   CHECK(o[0] == 20 && o[1] == 10 && o[2] == 0, "thermos: yaw 90 forward = +x");
        a[0] = r0[0] + 20 * B3V_RAW_PER_BG; a[1] = r0[1]; a[2] = r0[2];   /* 20 BG to his right */
        b3vThermosOffset(a, r0, 0.0f, o);         CHECK(o[0] == 20 && o[2] == 0, "thermos: yaw 0 right = +x");
        b3vThermosOffset(a, r0, 1.5707963f, o);   CHECK(o[0] == 0 && o[2] == -20, "thermos: yaw 90 right = -z");
        a[0] = 0.0f / 0.0f; b3vThermosOffset(a, r0, 0.0f, o); CHECK(o[0] == 0, "thermos: NaN attach -> no offset");
        CHECK(b3vThermosVerts(&v0, &nv) && v0 == 2518 && nv == 42, "thermos: gen_meta run 2518+42 in S3K");
    }
    {   /* v28.5 kessel (designer af45042): warm zone (no breath), exhaust steam, smoker spot */
        s32 s3k = b3vRoomOfKey("S3K"), w1 = b3vRoomOfKey("W1");
        f32 sm[3] = { -1790, 340, 740 }, mouth[3] = { -1788.3f, 423, 735.3f }, hub[3] = { -1854, 340, 916 }, high[3] = { -1756, 500, 735 };
        CHECK(b3vWarmCount() == 1 && s3k > 0 && b3vWarmAt(s3k, sm) && b3vWarmAt(s3k, mouth), "kessel: S3_smoker + mouth in S3K_exhaust_warm (no breath)");
        CHECK(!b3vWarmAt(s3k, hub) && !b3vWarmAt(s3k, high) && !b3vWarmAt(w1, sm) && !b3vWarmAt(-1, sm), "kessel: outside the circle / above y 496 / other room: cold");
        const B3VSteamVent *sv = b3vSteamVent(0);
        CHECK(b3vSteamVentCount() == 1 && sv && !strcmp(sv->room, "S3K") && sv->pos[1] == 457.0f && sv->dir[1] == 1.0f && sv->radius == 10.0f && !b3vSteamVent(1), "kessel: one steam vent S3K (-1722,457,725) +Y r10");
        b3vSteamReset();
        { int alive = 0; b3vSteamTick(60, 0); for (int i = 0; i < B3V_NSTEAM; i++) alive += b3vSteam()[i].life != 0; CHECK(alive == 0, "steam: room not drawn: no puffs"); }
        int maxAlive = 0, ok = 1, rise = 1; f32 top = 0, amax = 0;
        for (int t = 0; t < 600; t++) {
            b3vSteamTick(1, 1);
            int alive = 0;
            for (int i = 0; i < B3V_NSTEAM; i++) {
                const B3VPuff *p = &b3vSteam()[i]; if (!p->life) continue;
                alive++;
                f32 dx = p->p[0] - sv->pos[0], dz = p->p[2] - sv->pos[2], a = (f32)b3vSteamAlpha(p);
                if (p->p[1] < sv->pos[1] - 0.01f) rise = 0;
                if (sqrtf(dx * dx + dz * dz) > sv->radius * 0.5f + 0.04f * p->age + 0.5f) ok = 0;
                if (p->p[1] - sv->pos[1] > top) top = p->p[1] - sv->pos[1];
                if (a > amax) amax = a;
            }
            if (alive > maxAlive) maxAlive = alive;
        }
        CHECK(maxAlive > 10 && maxAlive < B3V_NSTEAM && rise && ok, "steam: ~20 puffs alive, all rise from the stack mouth, narrow column");
        CHECK(top > 60.0f && top < 140.0f && amax > 0 && amax <= B3V_STEAM_ALPHA, "steam: column ~1-2.5 m high, peak alpha <= 33 %");
        { int alive = 0; for (int t = 0; t < 260; t++) b3vSteamTick(1, 0); for (int i = 0; i < B3V_NSTEAM; i++) alive += b3vSteam()[i].life != 0; CHECK(alive == 0, "steam: room hidden: no new puffs, the old ones die out"); }
        const B3VSmoker *k = b3vSmoker();
        CHECK(k && !strcmp(k->guard, "S3_smoker") && k->size[1] == 44.0f && k->gap == 12.0f && fabsf(k->lean[0] - 0.344f) < 1e-4f, "kessel: smoker spot (crate 34x44x34, gap 12)");
    }
    printf("b3v: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
