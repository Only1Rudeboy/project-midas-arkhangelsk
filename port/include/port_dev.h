/**
 * port_dev.h - v12: test-only environment switches.
 *
 * PORT_DEV_ENV("GE_X") is getenv("GE_X") in a MIDAS_DEV_HARNESS build (the box
 * test builds) and a constant NULL in a release build, so the screenshot
 * harness hooks (GE_MENU, GE_STAGE, GE_HUDTEST, GE_JOYPORT_AUTO, ...) cannot be
 * reached - or accidentally left set - on a player's machine. Player-facing
 * switches are midas.ini keys instead (portCfgKnob, video.c).
 */
#ifndef PORT_DEV_H
#define PORT_DEV_H
#include <stdlib.h>
#ifdef MIDAS_DEV_HARNESS
#define PORT_DEV_ENV(name) getenv(name)
#else
#define PORT_DEV_ENV(name) ((char *) 0)
#endif
#endif
