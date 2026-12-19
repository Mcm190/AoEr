// The port's own mark, "AOE" in slanted bars, as convex quads in a unit box (x to the right, y down); tools/build/icon.py
// draws the icon from the same numbers. Nothing of it comes from the game.
#pragma once

#define AOE_W 0.64f       // a letter's width, its height being 1
#define AOE_T 0.21f       // a bar's thickness
#define AOE_GAP 0.13f     // between letters
#define AOE_SLANT 0.24f   // how far the top leans right of the bottom
#define AOE_ADVANCE (AOE_W + AOE_GAP)
#define AOE_WIDTH (3 * AOE_W + 2 * AOE_GAP + AOE_SLANT)

typedef struct { int letter; float x[4], y[4]; } AoeQuad;   // before the slant; clockwise from the top left

static const AoeQuad kAoe[] = {
    {0, {0, AOE_W, AOE_W, 0}, {0, 0, AOE_T, AOE_T}},
    {0, {0, AOE_T, AOE_T, 0}, {AOE_T, AOE_T, 1, 1}},
    {0, {AOE_W - AOE_T, AOE_W, AOE_W, AOE_W - AOE_T}, {AOE_T, AOE_T, 1, 1}},
    {0, {AOE_T, AOE_W - AOE_T, AOE_W - AOE_T, AOE_T}, {0.42f, 0.42f, 0.61f, 0.61f}},
    {1, {0, AOE_W, AOE_W, 0}, {0, 0, AOE_T, AOE_T}},
    {1, {0, AOE_T, AOE_T, 0}, {AOE_T, AOE_T, 1 - AOE_T, 1 - AOE_T}},
    {1, {AOE_W - AOE_T, AOE_W, AOE_W, AOE_W - AOE_T}, {AOE_T, AOE_T, 1 - AOE_T, 1 - AOE_T}},
    {1, {0, AOE_W, AOE_W, 0}, {1 - AOE_T, 1 - AOE_T, 1, 1}},
    {2, {0, AOE_W, AOE_W, 0}, {0, 0, AOE_T, AOE_T}},
    {2, {0, AOE_T, AOE_T, 0}, {AOE_T, AOE_T, 1, 1}},
    {2, {AOE_T, AOE_W * 0.84f, AOE_W * 0.84f, AOE_T}, {0.42f, 0.42f, 0.61f, 0.61f}},
    {2, {AOE_T, AOE_W, AOE_W, AOE_T}, {1 - AOE_T, 1 - AOE_T, 1, 1}},
};
