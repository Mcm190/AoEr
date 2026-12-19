// The game's output size, render size, graphics quality and frame rate from the settings (game_video.c)
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Append startup options to a bounded, in-memory copy of UECommandLine.txt.
int game_video_options(char *out, size_t capacity);
int game_video_render_size(const char *quality, int *w, int *h);   // what a AOER_TEMPORAL_QUALITY draws at now; 0 unknown
int game_video_columns(int lines);               // the output's width for its lines, with AOER_ASPECT
void game_video_temporal(int on);   // each frame: Unreal's temporal pass (which the upscaler takes over) for its FXAA
#ifdef __cplusplus
}
#endif
