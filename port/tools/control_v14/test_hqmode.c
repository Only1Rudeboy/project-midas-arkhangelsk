/* control_v14 part C: HQ Mode switch + ini compatibility (port_switches.c, port_hqmode.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <PR/ultratypes.h>
s32 g_PortTexCache, g_PortTexEvict, g_PortTexHdAfterUpload;
#include "../../src/port_switches.c"
#include "../../src/port_hqmode.c"
static int fails;
#define CHECK(c, ...) do { if (c) { printf("PASS "); printf(__VA_ARGS__); printf("\n"); } else { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void reset(void) { swFind("hq_mode")->val = 1; sHqSeen = 0; }
static int applied = -1;
static void cb(s32 on) { applied = on; }
int main(void)
{
    char buf[4096]; FILE *f; s32 v;
    unsetenv("GE_TRAINV3TEX");
    reset();
    CHECK(portHqMode() == 1, "default = HQ");
    reset(); portSwitchIniSet("train_textures", "0");
    CHECK(portHqMode() == 0, "old ini with only train_textures=0 keeps Original");
    reset(); portSwitchIniSet("train_textures", "1");
    CHECK(portHqMode() == 1, "old ini with only train_textures=1 keeps HQ");
    reset(); portSwitchIniSet("hq_mode", "0"); portSwitchIniSet("train_textures", "1");
    CHECK(portHqMode() == 0, "hq_mode first, stale train_textures after: hq_mode wins");
    reset(); portSwitchIniSet("train_textures", "1"); portSwitchIniSet("hq_mode", "0");
    CHECK(portHqMode() == 0, "train_textures first, hq_mode after: hq_mode wins");
    reset(); portSwitchIniSet("hq_mode", "off");
    CHECK(portHqMode() == 0 && portSwitch("train_textures") == 0, "legacy key reads the same switch");
    reset();
    CHECK(portSwitchOptionGet("hq_mode", &v) && v == 1, "options row hq_mode readable");
    CHECK(portSwitchOptionSet("hq_mode", 0) && portHqMode() == 0, "options row sets the switch");
    CHECK(portSwitchOptionSet("train_textures", 1) && portHqMode() == 1, "console alias train_textures sets it too");
    setenv("GE_TRAINV3TEX", "0", 1);
    CHECK(portHqMode() == 0 && portHqModeEnvFixed(), "GE_TRAINV3TEX=0 wins over the ini");
    setenv("GE_TRAINV3TEX", "1", 1); portSwitchOptionSet("hq_mode", 0);
    CHECK(portHqMode() == 1, "GE_TRAINV3TEX=1 wins over the ini");
    unsetenv("GE_TRAINV3TEX");
    CHECK(!portHqModeEnvFixed(), "no env: switch not fixed");
    reset(); portSwitchOptionSet("hq_mode", 0);
    f = tmpfile(); portSwitchWriteIni(f); rewind(f); buf[fread(buf, 1, sizeof(buf) - 1, f)] = 0; fclose(f);
    CHECK(strstr(buf, "hq_mode=0\n") && strstr(buf, "train_textures=0\n"), "default ini writes hq_mode and the legacy key");
    /* the written ini read back by a new build and an old build */
    reset(); portSwitchIniSet("hq_mode", "0"); portSwitchIniSet("train_textures", "0");
    CHECK(portHqMode() == 0, "round trip keeps Original");
    CHECK(portHqModeRegister("future_level", 30, "test", cb) && portHqModeUserCount() == 3, "registration table takes a future level");
    reset(); sHqLast = -1; portHqModeTick(); portSwitchOptionSet("hq_mode", 0);
    CHECK(portHqModeTick() == 1 && applied == 0, "live switch reaches the registered callback (HQ -> Original)");
    portSwitchOptionSet("hq_mode", 1);
    CHECK(portHqModeTick() == 1 && applied == 1, "live switch back (Original -> HQ)");
    CHECK(portHqModeTick() == 0, "no change: no callback");
    printf(fails ? "HQMODE FAIL %d\n" : "ALL hq_mode tests PASS\n", fails);
    return fails != 0;
}
