// nn::oe functions AoEr imports that totk-pc-recomp does not replace (ov_system.c has the rest).
#include <string.h>

#include "host.h"
#include "version.h"

// The dump has no control.nacp, which the SDK reads the version from: the version of the copy the game code was
// generated from (version.c).

// void nn::oe::GetDisplayVersion(DisplayVersion *out): char[16]
static void ov_display_version(Cpu *c) {
    char *out = arg_p(c, 0);
    if (!out) return;
    const char *v = rt_version()->display;
    memset(out, 0, 16);
    memcpy(out, v, strlen(v) < 15 ? strlen(v) : 15);
}

// int nn::oe::GetCurrentGraphicsScale(): 0 full, 1 or 2 when the console asks for a smaller picture. Elliot indexes
// three-entry tables with it (main+0x5216a0: frame budget 1, 0.88, 0.84; screen percentage 1, 0.8, 0.667); the 10 of
// eden-nx2's notes read past them, and its 3D was drawn at one pixel.
static void ov_graphics_scale(Cpu *c) { ret_x(c, 0); }

// Exit-request sections, server maintenance overlay, scale-change notifications: nothing for a host process to do.
static void ov_nothing(Cpu *c) { (void)c; }

HOST_OVERRIDE("_ZN2nn2oe17GetDisplayVersionEPNS0_14DisplayVersionE", ov_display_version);
HOST_OVERRIDE("_ZN2nn2oe23GetCurrentGraphicsScaleEv", ov_graphics_scale);
HOST_OVERRIDE("_ZN2nn2oe31EnterExitRequestHandlingSectionEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn2oe31LeaveExitRequestHandlingSectionEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn2oe40SendServerMaintenanceOverlayNotificationENS_4time9PosixTimeES2_", ov_nothing);
HOST_OVERRIDE("_ZN2nn2oe42SetGraphicsScaleChangedNotificationEnabledEb", ov_nothing);
