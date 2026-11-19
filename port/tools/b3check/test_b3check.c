/* b3check core unit tests (port_b3check_core.c, host build with -DB3C_HOST_TEST). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "../../src/port_b3check_core.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s (line %d)\n", m, __LINE__); } } while (0)

static const char *kEnvNames[8]; static const char *kEnvVals[8]; static int kEnvN;
static const char *fakeEnv(const char *n) { for (int i = 0; i < kEnvN; i++) if (!strcmp(kEnvNames[i], n)) return kEnvVals[i]; return NULL; }
static void setEnv(const char *n, const char *v) { kEnvNames[kEnvN] = n; kEnvVals[kEnvN] = v; kEnvN++; }

int main(void)
{
    B3cConfig c;
    /* ---- default OFF: nothing set = disabled, defaults intact */
    { char *av[] = { "ProjectMidas.exe", NULL }; kEnvN = 0;
      CHECK(b3cParseConfig(&c, 1, av, fakeEnv) == 0 && c.enabled == 0, "off without flag/env");
      CHECK(b3cParseConfig(&c, 0, NULL, NULL) == 0, "off with no argv/env");
      CHECK(c.diffRow == 3 && c.views == 3 && c.shotMaxW == 1280 && c.timeoutSec == 900 && c.walk == 1 && c.visible == 0 && c.introShots == 4, "defaults"); }
    /* a ROM path / other flags never enable it */
    { char *av[] = { "x", "D:\\roms\\ge.z64", "--rom-file=x", "--lang", "en", "--b3checkX", NULL };
      kEnvN = 0; CHECK(b3cParseConfig(&c, 6, av, fakeEnv) == 0, "unrelated args stay off"); }
    { kEnvN = 0; setEnv("GE_B3CHECK", "0"); char *av[] = { "x", NULL };
      CHECK(b3cParseConfig(&c, 1, av, fakeEnv) == 0, "GE_B3CHECK=0 off"); }
    { kEnvN = 0; setEnv("GE_B3CHECK", ""); char *av[] = { "x", NULL };
      CHECK(b3cParseConfig(&c, 1, av, fakeEnv) == 0, "GE_B3CHECK empty off"); }
    /* ---- enable paths */
    { char *av[] = { "x", "--b3check", NULL }; kEnvN = 0;
      CHECK(b3cParseConfig(&c, 2, av, fakeEnv) == 1 && c.diffRow == 3, "--b3check -> 007"); }
    { char *av[] = { "x", "--b3check=sa", "--b3check-views=5", "--b3check-rooms=S3K, S1,K1", "--b3check-timeout=1200", "--b3check-visible", "--b3check-nowalk", "--b3check-shotw=0", "--b3check-introshots=2", NULL }; kEnvN = 0;
      CHECK(b3cParseConfig(&c, 9, av, fakeEnv) == 1, "--b3check=sa enables");
      CHECK(c.diffRow == 1 && c.views == 5 && c.timeoutSec == 1200 && c.visible == 1 && c.walk == 0 && c.shotMaxW == 0 && c.introShots == 2, "argv options");
      CHECK(!strcmp(c.rooms, "S3K, S1,K1"), "rooms kept"); }
    { kEnvN = 0; setEnv("GE_B3CHECK", "1"); char *av[] = { "x", NULL };
      CHECK(b3cParseConfig(&c, 1, av, fakeEnv) == 1 && c.diffRow == 3, "GE_B3CHECK=1 -> 007 (1 is on, not Secret Agent)"); }
    { kEnvN = 0; setEnv("GE_B3CHECK", "agent"); setEnv("GE_B3CHECK_VIEWS", "99"); setEnv("GE_B3CHECK_TIMEOUT", "5"); setEnv("GE_B3CHECK_WALK", "0"); char *av[] = { "x", NULL };
      CHECK(b3cParseConfig(&c, 1, av, fakeEnv) == 1 && c.diffRow == 0, "GE_B3CHECK=agent");
      CHECK(c.views == B3C_MAX_VIEWS && c.timeoutSec == 60 && c.walk == 0, "env clamps"); }
    { kEnvN = 0; setEnv("GE_B3CHECK", "on"); setEnv("GE_B3CHECK_DIFF", "00"); char *av[] = { "x", "--b3check-views=abc", NULL };
      CHECK(b3cParseConfig(&c, 2, av, fakeEnv) == 1 && c.diffRow == 2 && c.views == 3, "GE_B3CHECK_DIFF=00, bad number ignored"); }
    /* argv wins over env */
    { kEnvN = 0; setEnv("GE_B3CHECK", "agent"); char *av[] = { "x", "--b3check=007", NULL };
      CHECK(b3cParseConfig(&c, 2, av, fakeEnv) == 1 && c.diffRow == 3, "argv over env"); }
    CHECK(b3cParseDiff("Agent") == 0 && b3cParseDiff("SA") == 1 && b3cParseDiff("00") == 2 && b3cParseDiff("007") == 3 && b3cParseDiff("x") == -1 && b3cParseDiff(NULL) == -1, "diff names");
    CHECK(!strcmp(b3cDiffName(3), "007") && !strcmp(b3cDiffName(9), "?"), "diff text");

    /* ---- stop picking */
    { B3cCand k[6] = { {{0,0,0},1,0}, {{50,0,0},1,2}, {{10,0,0},1,3}, {{100,0,0},1,3}, {{0,0,0},2,4}, {{5,0,0},3,1} };
      f32 org[3] = { 90, 0, 0 };
      CHECK(b3cPickStop(1, org, k, 6) == 3, "hub nearest the room origin");
      CHECK(b3cPickStop(2, org, k, 6) == 4, "named");
      CHECK(b3cPickStop(3, org, k, 6) == 5, "passage side");
      CHECK(b3cPickStop(9, org, k, 6) == -1, "room without waypoint");
      B3cCand d[2] = { {{0,0,0},7,0}, {{0,0,40},7,2} };
      CHECK(b3cPickStop(7, org, d, 2) == 1, "path before door side"); }

    /* ---- route order */
    { const char *keys[5] = { "W1", "S3K", "K1", "S1", "G5" }; f32 y[5] = { 93, 340, -420, -420, -840 };
      s32 out[8], unk, n;
      n = b3cOrderRooms(keys, y, 5, NULL, out, 8, &unk);
      CHECK(n == 5 && out[0] == 1 && out[1] == 0 && out[2] == 2 && out[3] == 3 && out[4] == 4 && unk == 0, "top down, stable");
      n = b3cOrderRooms(keys, y, 5, "s1, K1,XX,S1,g5", out, 8, &unk);
      CHECK(n == 3 && out[0] == 3 && out[1] == 2 && out[2] == 4 && unk == 1, "filter order, case-insensitive, once, unknown counted");
      n = b3cOrderRooms(keys, y, 5, "W1,S3K,K1", out, 2, &unk);
      CHECK(n == 2, "maxOut respected"); }

    /* ---- angles */
    CHECK(fabsf(b3cViewYaw(350, 1, 4) - 80) < 1e-3f && fabsf(b3cViewYaw(0, 2, 4) - 180) < 1e-3f && fabsf(b3cViewYaw(10, 0, 0) - 10) < 1e-3f, "view yaw");
    { f32 a[3] = { 0, 0, 0 }, n[3] = { 0, 0, 10 }, e[3] = { 10, 0, 0 };
      CHECK(fabsf(b3cYawTo(a, n) - 0.0f) < 1e-3f || fabsf(b3cYawTo(a, n) - 360.0f) < 1e-3f, "+z = 0");
      CHECK(fabsf(b3cYawTo(a, e) - 270.0f) < 1e-3f, "+x = 270 (GE_GOTO convention)");
      CHECK(b3cYawTo(a, a) == 0.0f, "same point"); }

    /* ---- classification */
    CHECK(b3cClassifyBond(0, 5, 5, 0, 0, 120) == B3C_BOND_NO_TILE, "no tile");
    CHECK(b3cClassifyBond(1, 5, 5, -300, 0, 120) == B3C_BOND_FELL, "fell");
    CHECK(b3cClassifyBond(1, 6, 5, 0, 0, 120) == B3C_BOND_WRONG_ROOM, "wrong room");
    CHECK(b3cClassifyBond(1, 5, 5, -50, 0, 120) == B3C_BOND_OK, "ok (stairs)");
    CHECK(b3cClassifyBond(1, 6, -1, 0, 0, 120) == B3C_BOND_OK, "no room expectation");
    CHECK(b3cClassifyWalk(100, 10, 95, 0, 0, 0, 30, 120) == B3C_WALK_ARRIVED, "arrived");
    CHECK(b3cClassifyWalk(100, 60, 45, 0, 0, 0, 30, 120) == B3C_WALK_PARTIAL, "partial");
    CHECK(b3cClassifyWalk(100, 98, 3, 0, 0, 0, 30, 120) == B3C_WALK_STUCK, "stuck");
    CHECK(b3cClassifyWalk(100, 98, 60, 0, 0, 0, 30, 120) == B3C_WALK_STUCK, "walked in circles = stuck");
    CHECK(b3cClassifyWalk(100, 10, 95, -400, 0, -10, 30, 120) == B3C_WALK_FELL, "fell while walking");
    CHECK(b3cClassifyWalk(100, 10, 95, -420, 0, -420, 30, 120) == B3C_WALK_ARRIVED, "stairs down are no fall");
    CHECK(!strcmp(b3cBondText(B3C_BOND_REFUSED), "teleport_refused") && !strcmp(b3cWalkText(B3C_WALK_SKIPPED), "skipped"), "texts");
    { f32 a[3] = { 0, 0, 0 }, b[3] = { 5, 10, 5 }, c2[3] = { 5, 100, 5 }, d[3] = { 30, 0, 0 };
      CHECK(b3cOverlap(a, b, 12) && !b3cOverlap(a, c2, 12) && !b3cOverlap(a, d, 12), "overlap"); }

    /* ---- text */
    { char b[64];
      b3cSafeName(b, sizeof(b), "S3_start/../x y"); CHECK(!strcmp(b, "S3_start____x_y"), "safe name");
      b3cSafeName(b, 4, "abcdef"); CHECK(!strcmp(b, "abc"), "safe name cap");
      b3cJsonEsc(b, sizeof(b), "a\"b\\c\nd\x01"); CHECK(!strcmp(b, "a\\\"b\\\\c\\nd\\u0001"), "json escape");
      b3cJsonEsc(b, 5, "abcdefgh"); CHECK(strlen(b) == 4, "json escape cap");
      b3cShotName(b, sizeof(b), 7, "K1_guard1", 2); CHECK(!strcmp(b, "007_K1_guard1_v2.png"), "shot name");
      b3cShotName(b, sizeof(b), 123, "", 0); CHECK(!strcmp(b, "123_stop_v0.png"), "shot name default");
      b3cShotName(b, sizeof(b), 0, "intro_t04", 0); CHECK(!strcmp(b, "000_intro_t04_v0.png"), "intro shot name"); }

    /* ---- image */
    { unsigned char img[4 * 2 * 3], out[4 * 2 * 3]; s32 ow, oh, f;
      for (int i = 0; i < 8; i++) { img[i * 3] = (unsigned char)(i * 10); img[i * 3 + 1] = 0; img[i * 3 + 2] = 255; }
      f = b3cDownscale(img, 4, 2, 2, out, &ow, &oh);
      CHECK(f == 2 && ow == 2 && oh == 1, "downscale size");
      CHECK(out[0] == (0 + 10 + 40 + 50) / 4 && out[2] == 255 && out[3] == (20 + 30 + 60 + 70) / 4, "box filter");
      f = b3cDownscale(img, 4, 2, 0, out, &ow, &oh);
      CHECK(f == 1 && ow == 4 && !memcmp(out, img, sizeof(img)), "no cap = copy");
      memcpy(out, img, sizeof(img)); f = b3cDownscale(out, 4, 2, 3, out, &ow, &oh);
      CHECK(f == 2 && ow == 2 && out[0] == 25, "in place");
      CHECK(!b3cIsBlank(img, 4, 2, 6), "not blank");
      memset(out, 7, sizeof(out)); CHECK(b3cIsBlank(out, 4, 2, 6), "blank"); }

    printf("b3check core: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
