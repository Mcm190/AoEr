# AoEr

A native PC static recompilation of **The Adventures of Elliot: The Millennium Tales** (Nintendo Switch 2, title ID
`0400B6302227E000`, 1.1.0), built on the pipeline of [FZFr](https://github.com/Mcm190/FZFr). No emulator and no JIT: the
game's ARM64 code becomes C and then x86-64, its shaders become SPIR-V ahead of time, and a PC runtime stands in for the
console.

**You need your own dump of the game.** Nothing from the game is in this repository: no code, art, music or keys.

## Status: in development

Boots on Linux (Vulkan 1.3) through the logos to the title screen, the main menu and the start of a new game at 60 fps.
Not yet played through. Most, not all, of the game's 51,501 shader programs translate; `failed.tsv` in the shader output
folder lists the rest.

## How it differs from FZFr

- **Unreal packages**: `tools/shaders/elliot.py` reads the shader libraries from the game's `.utoc`/`.ucas` containers.
- **Programs bound stage by stage**: Unreal binds its vertex and pixel programs apart.
  `runtime/gfx/nvn/api/nvn_prog_bind.c` joins what is bound into one program for each draw.
- **Display settings**: resolution, aspect ratio, render scale and effects go to the engine as start-up options
  (`runtime/core/boot/game_video.c`).

## Building for development

```sh
python3 recomp/gen.py --exefs local/exefs --jobs 8
python3 tools/build/build.py --sysroot build/sysroot --debug --gen-opt 1 --exefs local/exefs --romfs GAME.nup
build/AoEr-debug --play
```

`AOER_PAIRS=0` starts in about 3 seconds without compiling the pipelines ahead. Everything made from the dump stays in
`build/` and `local/`, which git ignores. Do not share those folders.

Licensed under the GPL 3.0. See [CREDITS.md](CREDITS.md).
