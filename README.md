<div align="center">
  <h1>AoEr</h1>
  <p><strong>A native PC static recompilation of The Adventures of Elliot: The Millennium Tales. No emulator, no JIT.</strong></p>
  <p>
    <a href="https://github.com/Mcm190/AoEr/releases/latest"><img src="https://img.shields.io/badge/release-v1.0.1-ff4d6d?style=flat-square" alt="Release v1.0.1"></a>
    <img src="https://img.shields.io/badge/type-Static%20Recompilation-00c896?style=flat-square" alt="Static Recompilation">
    <img src="https://img.shields.io/badge/platform-Windows%20%7C%20Linux-1f6feb?style=flat-square" alt="Platforms: Windows and Linux">
    <img src="https://img.shields.io/badge/graphics-Vulkan%201.3-ac162c?style=flat-square" alt="Vulkan 1.3">
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue?style=flat-square" alt="License: GPL-3.0"></a>
  </p>
</div>

**AoEr** turns your own copy of **The Adventures of Elliot: The Millennium Tales** (Nintendo Switch 2) into a native
x86-64 PC program. The game's ARM64 code becomes C and then PC machine code, its shaders become SPIR-V, both ahead of
time, and a PC runtime stands in for the console. It is built on [FZFr](https://github.com/Mcm190/FZFr).
 
> [!IMPORTANT]
> **You need your own legally dumped copy of the game.** Nothing from the game is in this repository or in the
> downloads: no code, no art, no music, no keys. AoEr does not download or decrypt games.

![The Adventures of Elliot running natively on PC](docs/images/gameplay.jpg)

## Features

- **Up to 4K** at 60 fps.
- **Ultrawide**: 21:9, 32:9 or the shape of your window, with more of the world on both sides.
- **AMD FSR 3.1** on every graphics card, at native resolution or from a smaller picture, with adjustable sharpness.
- **Keyboard, mouse and controllers**, with every key and button remappable.
- **PC options in the game** with **F1** or **Esc**: window or full screen, VSync, resolution, shape, upscaling.
- **One setup for everything**: it brings its own compiler and tools, and supports **RecompLauncher Easy Setup** and **Recomp Achievements** (all 44 Steam achievements).

![The game in 21:9](docs/images/ultrawide.jpg)

## Download and play

1. Download the setup for your system from [**Releases**](https://github.com/Mcm190/AoEr/releases/latest):
   - **Windows**: `AoEr-Setup-1.0.1-windows.exe`
   - **Linux**: `AoEr-Setup-1.0.1-x86_64.AppImage` (`chmod +x` first)
2. Open it, pick your copy of the game (`.nup`, or `exefs/` and `romfs/` folders) and a folder for the result, then
   click **Build**.
3. Click **Play**. From then on, run `AoEr` (`AoEr.exe` on Windows) in that folder.

The build took 18 minutes on a Ryzen 7 5800X under Linux. It needs the internet once, to fetch NVIDIA's shader
disassembler from NVIDIA, which cannot be redistributed.

### Requirements

| | |
|---|---|
| **Game** | The Adventures of Elliot: The Millennium Tales **1.1.0** (title ID `0400B6302227E000`), as a decrypted `.nup` package or `exefs/` and `romfs/` folders |
| **OS** | 64-bit Windows 10 or 11, or Linux with glibc 2.31 or newer |
| **CPU** | x86-64 with AVX2 |
| **GPU** | A Vulkan 1.3 driver. Tested on AMD only, see [what was tested](CHANGELOG.md) |
| **Memory and disk** | 16 GB RAM recommended for the build; 28 GB on disk once built, more during the build |

## Pictures

| PC options (**F1**) | Keys and buttons |
| :---: | :---: |
| ![The graphics options over the game](docs/images/options.jpg) | ![The key table in the options](docs/images/controls.jpg) |

| Jungle ruins | Snow cave |
| :---: | :---: |
| ![The jungle ruins](docs/images/jungle.jpg) | ![The snow cave](docs/images/snow.jpg) |

| Lava ruins | Last dungeon |
| :---: | :---: |
| ![The lava ruins](docs/images/lava.jpg) | ![The last dungeon](docs/images/last.jpg) |

| Ultrawide in a window, 21:9 | Ultrawide, jungle ruins |
| :---: | :---: |
| ![The field in 21:9](docs/images/ultrawide.jpg) | ![The jungle ruins in 21:9](docs/images/ultrawide-jungle.jpg) |

## Controls

The keyboard and mouse start with the keys of the game's own PC release. The full table, and how to change it, is in
[docs/controls.md](docs/controls.md).

| Key | In the game |
|---|---|
| **W A S D** | Walk |
| **Left mouse**, **Right mouse** | First and second weapon |
| **F** or **Enter** | Act, talk, confirm |
| **Space** | Jump; back in menus |
| **Left Shift** | Guard |
| **Mouse** | Move the fairy |
| **Tab**, **M** | Map, menu |
| **F1** or **Esc** | PC options: change keys under **Controls** |
| **F11** | Full screen |

## Saves and settings

Both are in the folder you built: `profile/` holds your saves and `aoer.ini` your settings. Building again into the same
folder keeps them.

## Troubleshooting

- The logs are in the game folder: `logs/setup.log` for the build, `logs/aoer.log` for the game.
- Only version 1.1.0 of the game works.
- Please do not attach game files or built programs to issues.

## Build from source

See [docs/building.md](docs/building.md).

## Mods and translations

Loose mod files are picked up automatically. Copy a mod's `.pak`, `.utoc` and
`.ucas` files into `romfs/Elliot/Content/Paks/` in your built folder, no
renaming, and no PC installer. Remove those files again to uninstall the mod.

This is tested with a fan-made Brazilian Portuguese translation made for the
game's PC release, which worked as-is in AoEr 1.0.1. Translation mods like
that one only replace a `.locres` text file, which is the same on every
platform. That mod replaces the Spanish text, so it appears as
"Português (Brasil)" under Settings → Language: pick it there, or set
`lang = es` in `aoer.ini`. Until you do, the game starts in English, because
`aoer.ini` asks for your system language and the game has no Brazilian
Portuguese of its own.

Other kinds of PC mod are not tested and may not work. In particular, a mod
that bundles PC-cooked `.uasset` files, or an `.utoc` made for an older
IoStore version than the game's (version 8), is not safe to drop in whole.
Mods are not supported: if something breaks, take the mod files back out
before reporting it. Thanks to marcelosaltori for testing this and pointing it out.

## Credits

AoEr is built on FZFr and on [mkw-recomp](https://github.com/adriadam10/mkw-recomp) by Adrià
([@adriadam10](https://github.com/adriadam10)), where the recompiler, the runtime, the shader translator and the options
menu come from. The full list is in [CREDITS.md](CREDITS.md).

## Legal

AoEr is an independent fan project. It is not made, endorsed or supported by Nintendo, Square Enix or Claytechworks.
Names and trademarks belong to their owners and are used only to say what AoEr works with. Use it only with a game you
own, and do not share your copy or the program built from it.

The code is under the [GNU GPL v3](LICENSE), except for the third-party parts listed in [CREDITS.md](CREDITS.md).
