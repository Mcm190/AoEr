// Elliot reads UECommandLine.txt when the engine starts. Request the PC output size
// in that handle only. The archive and any other reads remain byte-identical.
#include "game_video.h"
#include "cfg.h"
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

int game_rate(void) { return atoi(cfg_value("AOER_FPS")) == 120 ? 120 : 60; }

int game_video_options(char *out, size_t capacity) {
    int h = output_lines(), w = game_video_columns(h);
    int fps = atoi(cfg_value("AOER_FPS"));
    if (fps != 30 && fps != 120) fps = 60;
    double share = render_share(cfg_value("AOER_TEMPORAL_QUALITY"));
    int pct = !strcmp(cfg_value("AOER_TEMPORAL"), "off") ? 100 : (int)(100 * share + 0.5);
    int distance = cfg_int_in("AOER_DRAW_DISTANCE", 30, 100);
    const char *quality = cfg_value("AOER_QUALITY");
    int q = !strcmp(quality, "low") ? 0 : !strcmp(quality, "medium") ? 1 : !strcmp(quality, "high") ? 2 : 3;
    int n = snprintf(out, capacity,
        " -ResX=%d -ResY=%d -ForceRes -ini:Engine:[SystemSettings]:r.SetRes=%dx%d,"
        "[SystemSettings]:t.MaxFPS=%d,[SystemSettings]:r.DynamicRes.OperationMode=0,"
        "[SystemSettings]:r.ScreenPercentage=%d,[SystemSettings]:r.ViewDistanceScale=%d.%02d,"
        "[SystemSettings]:sg.ShadowQuality=%d,[SystemSettings]:sg.EffectsQuality=%d,"
        "[SystemSettings]:r.MotionBlurQuality=%d,[SystemSettings]:r.SceneColorFringeQuality=%d,"
        "[SystemSettings]:r.Tonemapper.Quality=%d,"
        "[/Script/Engine.LocalPlayer]:AspectRatioAxisConstraint=AspectRatio_MaintainYFOV",
        w, h, w, h, fps, pct, distance / 100, distance % 100, q, q,
        cfg_bool("AOER_MOTION_BLUR") ? 4 : 0, cfg_bool("AOER_CHROMATIC_ABERRATION") ? 1 : 0,
        cfg_bool("AOER_VIGNETTE") ? 5 : 1);
    if (n <= 0 || (size_t)n >= capacity) return 0;
    const char *more = getenv("AOER_UE_OPTIONS");   // diagnosis: more options, as "-ini:Engine:[SystemSettings]:r.Fog=0"
    if (more && *more) {
        int m = snprintf(out + n, capacity - (size_t)n, " %s", more);
        if (m > 0 && (size_t)(n + m) < capacity) n += m;
        else out[n] = 0;
    }
    return n;
}
