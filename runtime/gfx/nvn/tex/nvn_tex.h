// NVN texture storage layout (Tegra X1 block-linear), see nvn_tex.c.
// Ported from MacNativeGames games/totk/third_party/d2r_gfx/gfx/nvn/nvn_tex.h @ b75be8cf (zlib, deko3d-derived; see nvn_tex.c).
// nvn_texdesc and nvn_texlayout are defined in nvn_obj.h.
#pragma once
#include <stdint.h>
#include "nvn_obj.h"

void nvn_tex_layout(const nvn_texdesc *d, nvn_texlayout *o);
uint64_t nvn_tex_level_offset(const nvn_texdesc *d, unsigned level);
int nvn_fmt_bpb(int format, int *bw, int *bh);   // Bytes per block (0 = unknown format), block width and height
// Block height / block depth actually used by level `level` (log2 of the GOB count): the per-level block height shrinks with that level's row count (block rows), and deswizzling uses it level by level
void nvn_tex_level_tiles(const nvn_texdesc *d, unsigned level, unsigned *tileH, unsigned *tileD);
// NVNtextureSparseTileLayout of d (nvn2.c): levels with whole 64 KiB tiles, then the tile's width, height, depth in texels
void nvn_sparse_tile_layout(const nvn_texdesc *d, int32_t out[4]);

/* LINEAR_RENDER_TARGET (0x40) uses pitch storage even without LINEAR (0x10).
   TotK's CPU-loaded water height/mask textures use that flag alone. */
static inline int nvn_tex_is_linear(const nvn_texdesc *d) { return (d->flags & 0x50) != 0; }
// Unreal's index of baked light (Volumetric Lightmap indirection: 3D, RGBA8UI, written by compute). The game writes only
// the cells near a level's geometry and counts on zero in the others; its recycled storage holds old assets, which
// flooded the fog with coloured light after going through a door (3 to 5 of 9, snow cave).
static inline int nvn_tex_starts_empty(const nvn_texdesc *d) {
    return d->target == 2 /* 3D */ && d->format == 0x27 /* RGBA8UI */ && (d->flags & 4 /* image */);
}
static inline uint32_t nvn_tex_linear_stride(const nvn_texdesc *d) {
    if (d->stride) return d->stride;
    int bw, bh; int bpb = nvn_fmt_bpb(d->format, &bw, &bh);
    uint32_t align = (d->flags & 0x40) ? 128 : 32;
    return (((d->width + bw - 1) / bw) * bpb + align - 1) & ~(align - 1);
}
