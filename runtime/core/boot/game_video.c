// Elliot reads UECommandLine.txt when the engine starts. Request the PC output size
// in that handle only. The archive and any other reads remain byte-identical.
#include "game_video.h"
#include "cfg.h"
#include "gamelib.h"
#include "gfx.h"
#include "host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int output_lines(void) {
    int lines = atoi(cfg_value("AOER_RESOLUTION"));   // "auto": 0
    if (lines >= 360 && lines <= 2160) return lines;
    int window = gfx_window_lines();
    return !window || window > 1440 ? 2160 : window > 1080 ? 1440 : window > 720 ? 1080 : 720;
}

// The output's columns for its lines: 16:9 or AOER_ASPECT's wider shape, in eights
int game_video_columns(int lines) {
    const char *a = cfg_value("AOER_ASPECT");
    double shape = 16 / 9.0;
    int w = 0, h = 0;
    if (!strcmp(a, "window") ? gfx_window_shape(&w, &h) : sscanf(a, "%d:%d", &w, &h) == 2)
        if (w > 0 && h > 0) shape = (double)w / h;
    if (shape < 16 / 9.0 * 1.005) return lines * 16 / 9;   // the game's 2D needs all of its 16:9
    if (shape > 32 / 9.0) shape = 32 / 9.0;
    return (int)(lines * shape / 8 + 0.5) * 8;
}

// The share of each axis the 3D picture has before the upscaler, by the names its makers give
static double render_share(const char *q) {
    return !strcmp(q, "quality") ? 1 / 1.5 : !strcmp(q, "balanced") ? 1 / 1.7
         : !strcmp(q, "performance") ? 0.5 : !strcmp(q, "ultra") ? 1 / 3.0 : 1;
}

int game_video_render_size(const char *quality, int *w, int *h) {
    double share = render_share(quality);
    int lines = output_lines();
    *w = (int)(game_video_columns(lines) * share + 0.5), *h = (int)(lines * share + 0.5);
    return gfx_window_lines() > 0 || atoi(cfg_value("AOER_RESOLUTION")) > 0;
}

int game_rate(void) { return 60; }

int game_video_options(char *out, size_t capacity) {
    int h = output_lines(), w = game_video_columns(h);
    double share = render_share(cfg_value("AOER_TEMPORAL_QUALITY"));
    int pct = !strcmp(cfg_value("AOER_TEMPORAL"), "off") ? 100 : (int)(100 * share + 0.5);
    // Frame rate, shadow and effect quality, view distance, motion blur, colour fringe and vignette are not here: the game
    // sets its own values after these options (read in the running game, 19/12/2026).
    int n = snprintf(out, capacity,
        " -ResX=%d -ResY=%d -ForceRes -ini:Engine:[SystemSettings]:r.SetRes=%dx%d,"
        "[SystemSettings]:r.DynamicRes.OperationMode=0,[SystemSettings]:r.ScreenPercentage=%d,"
        "[/Script/Engine.LocalPlayer]:AspectRatioAxisConstraint=AspectRatio_MaintainYFOV",
        w, h, w, h, pct);
    if (n <= 0 || (size_t)n >= capacity) return 0;
    // the same size for the output patch (recomp/patches-elliot.txt): the game asks for 1920x1080 after these options
    const RtGame *g = rt_game();
    if (g && g->patch_page) {
        uint32_t *size = (uint32_t *)(uintptr_t)(g->patch_page + 0x820);
        size[0] = (uint32_t)w, size[1] = (uint32_t)h;
        // and the shape a camera must have to keep its lock to 16:9: none (0) unless the output is wider
        float shape = w * 9 > h * 16 + 72 ? (float)w / (float)h * 0.998f : 0.f;
        memcpy(&size[2], &shape, sizeof shape);
    }
    const char *more = getenv("AOER_UE_OPTIONS");   // diagnosis: more options, as "-ini:Engine:[SystemSettings]:r.Fog=0"
    if (more && *more) {
        int m = snprintf(out + n, capacity - (size_t)n, " %s", more);
        if (m > 0 && (size_t)(n + m) < capacity) n += m;
        else out[n] = 0;
    }
    return n;
}

// Console variables the game sets itself after the command line (its own graphics settings), so the startup options do
// not hold for them. They are written where Unreal keeps them, at offsets in main of 1.1.0: a pointer to the value's
// two copies, the game thread's and the render thread's.
#define AA_METHOD 0x87b21c8ull           // r.AntiAliasingMethod: 1 FXAA, 2 TAA
#define DYNAMIC_RESOLUTION 0x87c1cc0ull  // r.DynamicRes.OperationMode: the game asks for 2, always on
#define SCREEN_PERCENTAGE 0x878ed18ull   // r.ScreenPercentage, a float: the game leaves 0, Unreal's own choice by screen

static uint32_t *variable(uint64_t offset) {
    const RtGame *g = rt_game();
    for (int i = 0; g && i < g->nmodules; i++)
        if (!strcmp(g->modules[i].name, "main") && offset < g->modules[i].size)
            return __atomic_load_n((uint32_t **)(uintptr_t)(g->modules[i].base + offset), __ATOMIC_ACQUIRE);
    return NULL;   // not set up yet when the pointer is still zero
}

static void variable_set(uint64_t offset, uint32_t value) {
    uint32_t *v = variable(offset);
    for (int i = 0; v && i < 2; i++)
        if (__atomic_load_n(&v[i], __ATOMIC_RELAXED) != value) __atomic_store_n(&v[i], value, __ATOMIC_RELAXED);
}

void game_video_temporal(int on) {
    uint32_t *aa = variable(AA_METHOD);
    for (int i = 0; aa && i < 2; i++)   // any other value is a scene's own and stays
        if (__atomic_load_n(&aa[i], __ATOMIC_RELAXED) == (on ? 1u : 2u)) __atomic_store_n(&aa[i], on ? 2 : 1, __ATOMIC_RELAXED);
    // the size the settings ask for, not one that follows the console's frame times. Unreal rounds a size up, so the
    // percentage stays just under: 1280 of 1920 at 2/3, not 1281
    float pct = on ? (float)(100 * render_share(cfg_value("AOER_TEMPORAL_QUALITY")) - 0.0005) : 100.f;
    uint32_t bits;
    memcpy(&bits, &pct, sizeof bits);
    variable_set(DYNAMIC_RESOLUTION, 0);
    variable_set(SCREEN_PERCENTAGE, bits);
}
