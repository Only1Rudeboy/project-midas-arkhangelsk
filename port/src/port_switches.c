/*
 * port_switches.c - v12: the player-facing switches that used to exist only
 * as GE_* environment variables, as [display] keys in midas.ini.
 *
 *   ini key              env (still wins when set)   default
 *   hd_textures          GE_NOHDTEX=1  -> 0          1
 *   hd_fonts             GE_NOHDFONT=1 -> 0          1
 *   hd_models            GE_NOMODELS=1 -> 0          1
 *   hd_crosshair         GE_NOHDXHAIR=1 -> 0         1 (v16: sight drawn at full resolution)
 *   font_jost            GE_FONT10=0   -> 0          1
 *   menu_barrel          GE_MENUBG=0/1               -1 (auto: on when the BMP exists)
 *   menu_barrel_alpha    GE_MENUBG_ALPHA             20 (0x14, the ROM's)
 *   rare_logo_opaque     GE_RARETEXT_OPAQUE=1        0
 *   texture_cache        -                           1 (Data/TexCache .mtc derived cache)
 *   texture_evict        -                           1 (free HD pictures per stage)
 *   hd_texture_memory    -                           1 (free the picture once uploaded)
 *   hd_texture_keep_mb   -                           128 (v24: with hd_texture_memory=1, uploaded pictures
 *                                                        stay in RAM up to this many MB; 0 = free at once)
 *   hq_mode              GE_TRAINV3TEX=0 -> 0        1 (v14 "HQ Mode", port_hqmode.c portHqMode)
 *   train_textures       (legacy alias of hq_mode)    read only while the ini has no hq_mode line
 *   piton_gloves         GE_PITON_GLOVE              0 (v-piton "Piton Gun Gloves": 1 = the Grapple
 *                                                        Laser in the glove, pitongun_glove.obj)
 *   anim_extras          -                           1 (v25 kill switch: 0 = stock animations only,
 *                                                        no extra deaths / golden headshot / idles;
 *                                                        port_animext.c g_PortAnimExtras, cl_anim_extras)
 *
 * video.c's [display] parser hands unknown keys here (portSwitchIniSet), and
 * the default-ini writer lists them (portSwitchWriteIni). Every reader keeps
 * its own env check first, so dev scripts behave as before.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <PR/ultratypes.h>

extern s32 g_PortTexCache, g_PortTexEvict, g_PortTexHdAfterUpload; /* port_textures.c */
extern s32 g_PortAnimExtras; /* port_animext.c (v25 kill switch) */

struct PortSwitch {
    const char *key;
    s32 def;
    s32 val;
    s32 *mirror; /* a global the reader uses directly, or NULL */
};

static struct PortSwitch sSw[] = {
    { "hd_textures",       1,    1,    NULL },
    { "hd_fonts",          1,    1,    NULL },
    { "hd_models",         1,    1,    NULL },
    { "hd_crosshair",      1,    1,    NULL },
    { "font_jost",         1,    1,    NULL },
    { "menu_barrel",       -1,   -1,   NULL },
    { "menu_barrel_alpha", 0x14, 0x14, NULL },
    { "rare_logo_opaque",  0,    0,    NULL },
    { "texture_cache",     1,    1,    &g_PortTexCache },
    { "texture_evict",     1,    1,    &g_PortTexEvict },
    { "hd_texture_memory", 1,    1,    &g_PortTexHdAfterUpload },
    { "hd_texture_keep_mb", 128, 128,  NULL },   /* v24: read by port_textures.c texHdKeepBudget */
    { "hq_mode",           1,    1,    NULL },
    { "anim_extras",       1,    1,    &g_PortAnimExtras },   /* v25 */
    { "piton_gloves",      0,    0,    NULL },   /* v-piton: read by port_pitongun.c portPitonGlove */
    { "ark_combat_ai",     1,    1,    NULL },   /* GM-27: Arkhangelsk tactical combat AI (0 = the original N64 AI) */
    { "ark_ai_debug",      0,    0,    NULL },   /* GM-27: the Arkhangelsk AI debug overlay */
};
/* control_v14: the old "Train Textures" key is an alias of hq_mode. An ini
 * written by an older build has only train_textures: it is used until a
 * hq_mode line is seen (either order in the file); every write emits both. */
static s32 sHqSeen;
#define NSW ((s32) (sizeof(sSw) / sizeof(sSw[0])))

static struct PortSwitch *swFind(const char *key)
{
    s32 i;
    if (key != NULL && strcasecmp(key, "train_textures") == 0) key = "hq_mode";
    for (i = 0; key != NULL && i < NSW; i++)
    {
        if (strcasecmp(sSw[i].key, key) == 0) return &sSw[i];
    }
    return NULL;
}

/** midas.ini value -> switch: on/off/yes/no/true/false/auto or a number. 1 = handled. */
s32 portSwitchIniSet(const char *key, const char *value)
{
    struct PortSwitch *w = swFind(key);
    const s32 legacy = key != NULL && strcasecmp(key, "train_textures") == 0;
    s32 v;

    if (w == NULL) return 0;
    if (legacy && sHqSeen) return 1;   /* hq_mode already set: the legacy line loses */
    if (!legacy && strcasecmp(key, "hq_mode") == 0) sHqSeen = 1;
    if (value == NULL) value = "";
    if (strcasecmp(value, "auto") == 0 || value[0] == '\0') v = w->def;
    else if (strcasecmp(value, "on") == 0 || strcasecmp(value, "yes") == 0 || strcasecmp(value, "true") == 0) v = 1;
    else if (strcasecmp(value, "off") == 0 || strcasecmp(value, "no") == 0 || strcasecmp(value, "false") == 0) v = 0;
    else v = (s32) strtol(value, NULL, 0);
    w->val = v;
    if (w->mirror != NULL) *w->mirror = v != 0;
    return 1;
}

/** The current value (the default for an unknown key: -1). */
int portSwitch(const char *key)
{
    struct PortSwitch *w = swFind(key);
    return w != NULL ? w->val : -1;
}

/** v3b: the options table's bridge (port_options.c optGet/optSet): only the
 * switches that have a menu row. 1 = handled. */
static s32 swHasRow(const char *key)
{
    return key != NULL && (strcasecmp(key, "hq_mode") == 0 || strcasecmp(key, "train_textures") == 0
                           || strcasecmp(key, "piton_gloves") == 0); /* v-piton */
}
s32 portSwitchOptionGet(const char *key, s32 *out)
{
    struct PortSwitch *w = swHasRow(key) ? swFind(key) : NULL;
    if (w == NULL || out == NULL) return 0;
    *out = w->val != 0;
    return 1;
}
s32 portSwitchOptionSet(const char *key, s32 value)
{
    struct PortSwitch *w = swHasRow(key) ? swFind(key) : NULL;
    if (w == NULL) return 0;
    w->val = value != 0;
    if (w->mirror != NULL) *w->mirror = w->val;
    return 1;
}

/** The default-ini writer's lines. */
void portSwitchWriteIni(FILE *f)
{
    s32 i;
    for (i = 0; f != NULL && i < NSW; i++)
    {
        if (strcmp(sSw[i].key, "menu_barrel") == 0 && sSw[i].val < 0) fprintf(f, "menu_barrel=auto\n");
        else fprintf(f, "%s=%d\n", sSw[i].key, (int) sSw[i].val);
        if (strcmp(sSw[i].key, "hq_mode") == 0) fprintf(f, "train_textures=%d\n", (int) sSw[i].val); /* legacy builds */
    }
}
