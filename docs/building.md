# Building from source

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

## The release packages

```sh
python3 tools/build/build.py --dist --runtime-only --sysroot build/sysroot     # Linux runtime
python3 tools/build/build.py --dist --runtime-only --target windows            # Windows runtime
python3 tools/build/dist.py --target linux      # or windows: the setup and the tools it brings
python3 tools/build/release.py --target linux   # or windows: build/release/AoEr-Setup-*
```

`.github/workflows/release.yml` does the same on GitHub. The packages hold nothing of the game: each player's setup
generates and compiles the game code from their own dump.
