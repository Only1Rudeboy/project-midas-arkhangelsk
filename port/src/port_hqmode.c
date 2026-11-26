/*
 * port_hqmode.c - control_v14 part C: "HQ Mode" (midas.ini [display] hq_mode).
 *
 * One switch for every high-quality replacement that belongs to a level or a
 * port-made asset (Original = the ROM look, HQ = the replacement). It is the
 * old "Train Textures" switch generalised:
 *
 *   ini      hq_mode=0|1 in [display] (default 1). An ini that has only the
 *            old key train_textures keeps its value: train_textures is read
 *            as hq_mode while no hq_mode line exists (port_switches.c), and
 *            every save writes both keys, so an older build reads the same.
 *   env      GE_TRAINV3TEX=0/1 still wins over the ini (dev scripts), as
 *            before; with it set the switch is fixed (portHqModeEnvFixed).
 *   accessor portHqMode() - the ONLY place an HD path asks. Users:
 *              port_textures.c   Data/Textures/Train on the Train stage
 *              port_trainpatch.c s_tpHq (level latch) + v4f live switch
 *              port_watch_hq.c   the HQ Seamaster watch model (all levels)
 *              port_pitongun.c   kHqObj: the three mines + the door decoder
 *                                + (Arkhangelsk) the 6-minute bomb
 *                                (<base>_hq.obj / low-poly <base>.obj, live
 *                                swap of loaded models: port_models.c)
 *            Rows (all the same switch, key hq_mode):
 *              port_options.c    TOGGLET "HQ Mode" Original / HQ
 *              front.c           GRAFIK sheet row
 *              port_watchpages.c watch options page row
 *
 * NOT gated by HQ Mode (they have their own switches, port_switches.c, and
 * are general packs rather than level replacements): hd_textures
 * (Data/Textures/Base + Options), hd_fonts, hd_models (Data/Models OBJ),
 * hd_crosshair, font_jost, menu_barrel. Architecture and gameplay (stan,
 * portals, setups, Control/Train runtime logic) are never gated.
 *
 * FUTURE LEVELS: add one row to kPortHqUsers below (name, level id or -1 for
 * all levels, what it swaps) and read portHqMode() in the asset path. For a
 * live switch (no level reload), give the row an apply callback via
 * portHqModeRegister(); portHqModeTick() calls it once per change with the
 * new value. Users that poll portHqMode() each frame (the Train v4f switch)
 * need no callback.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <PR/ultratypes.h>
/* include/ shadows the hosted <string.h> for C files: declare what is used */
extern int strcmp(const char *, const char *);

extern int portSwitch(const char *key);

s32 portHqModeEnvFixed(void)
{
    const char *e = getenv("GE_TRAINV3TEX");
    return e != NULL && e[0] != '\0';
}

s32 portHqMode(void)
{
    const char *e = getenv("GE_TRAINV3TEX");
    if (e != NULL && e[0] != '\0') return e[0] != '0';
    return portSwitch("hq_mode") != 0;
}

/* the registration table: documentation + optional live-apply callbacks */
struct PortHqUser {
    const char *name;
    s32 level;          /* LEVELID_*, -1 = every level */
    const char *what;
    void (*apply)(s32 on);
};

extern void portModelHqLive(s32 on);   /* port_models.c: the mines + door decoder, live */
#define PORT_HQ_MAXUSERS 16
static struct PortHqUser kPortHqUsers[PORT_HQ_MAXUSERS] = {
    { "train_textures", 25, "Data/Textures/Train pictures + room 53-55 material lists (live, port_trainpatch.c v4f)", NULL },
    { "watch_hq",       -1, "HQ Seamaster watch model on the watch menu (read per draw)", NULL },
    { "mine_props",     -1, "Remote/Timed/Proximity mine OBJs (world chr*mine + held *mine): low-poly <-> *_hq, live on placed / held mines (port_models.c portModelHqLive)", portModelHqLive },
    { "door_decoder",   -1, "Door decoder OBJs (chrdoordecoder + doordecoder): low-poly <-> *_hq, live (port_models.c portModelHqLive)", portModelHqLive },
    { "bomb6m",         -1, "Arkhangelsk 6-minute bomb OBJs on the bomb case (chrbomb6m + bomb6m): low-poly <-> *_hq, live (port_models.c portModelHqLive)", portModelHqLive },
};
static s32 sHqUsers = 5;
static s32 sHqLast = -1;

/** Register a future HQ user (1 = added; an existing name updates its callback). */
s32 portHqModeRegister(const char *name, s32 level, const char *what, void (*apply)(s32 on))
{
    s32 i;
    if (name == NULL) return 0;
    for (i = 0; i < sHqUsers; i++)
    {
        if (strcmp(kPortHqUsers[i].name, name) == 0)
        {
            kPortHqUsers[i].apply = apply;
            return 1;
        }
    }
    if (sHqUsers >= PORT_HQ_MAXUSERS) return 0;
    kPortHqUsers[sHqUsers].name = name;
    kPortHqUsers[sHqUsers].level = level;
    kPortHqUsers[sHqUsers].what = what != NULL ? what : "";
    kPortHqUsers[sHqUsers].apply = apply;
    sHqUsers++;
    return 1;
}

s32 portHqModeUserCount(void) { return sHqUsers; }
const char *portHqModeUserName(s32 i) { return (i >= 0 && i < sHqUsers) ? kPortHqUsers[i].name : NULL; }

/** Once per frame: hand a changed switch to the registered callbacks. Returns 1 on a change. */
s32 portHqModeTick(void)
{
    const s32 on = portHqMode();
    s32 i;
    if (sHqLast < 0) { sHqLast = on; return 0; }
    if (on == sHqLast) return 0;
    sHqLast = on;
    printf("hq_mode: %s (%d users)\n", on ? "HQ" : "Original", (int) sHqUsers);
    for (i = 0; i < sHqUsers; i++)
    {
        if (kPortHqUsers[i].apply != NULL) kPortHqUsers[i].apply(on);
    }
    return 1;
}
