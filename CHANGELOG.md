# Changelog

## 1.0.1

- **RecompLauncher Easy Setup**: the Linux AppImage now carries `recomplauncher.json`, with headless setup
  (`--recomplauncher`), `RECOMPLAUNCHER_DATA` support, and in-place updates from the copy kept in the launcher's
  `recompdata` folder.
- **Recomp Achievements (44/44 Steam parity)**: bridges the game's built-in Unreal Engine 5 achievement subsystem
  directly to RecompLauncher's Recomp Achievements SDK (`rl_achievements`), unlocking all 44 achievements matching the
  Steam release and persisting unlocked events in `profile/achievements.json`.

## 1.0.0

**The first release: The Adventures of Elliot: The Millennium Tales as a native PC program, for Windows and Linux.**

- **One setup for everything.** Choose your own dump of version 1.1.0 and a folder, and click **Build**. The setup brings
  its own compiler and tools, and nothing of the game is in the download.
- **Up to 4K at 60 fps.** 720p, 900p, 1080p, 1440p and 2160p output.
- **Ultrawide.** 21:9, 32:9 or the shape of your window. The camera shows more of the world on both sides, and the HUD
  moves to the edges.
- **AMD FSR 3.1** in the place of the engine's own anti-aliasing, at native resolution or from a smaller picture.
- **Keyboard, mouse and controllers.** The keys of the game's own PC release, all of them remappable. See
  [Controls](docs/controls.md).
- **PC options** in the game with **F1** or **Esc**: only settings that do something in this game.

### Testing and limits

- Tested on one PC: Radeon RX 9070 XT and Ryzen 7 5800X, at 1440p and 4K in 16:9 and at 1440p in 21:9. The Linux build ran
  on Fedora, the Windows build under Proton.
- **Not tested:** Windows itself, NVIDIA and Intel graphics, 32:9, and the game from start to end. Only the first field
  and a selection of caves and ruins up to the last dungeon were visited, some of them by a test command.
- 4K at native resolution can fall below 60 fps. Choose a smaller **Render resolution** if it does.
- In ultrawide, the game's fades to black cover only the 16:9 middle, for a moment after loading.
- One of the game's shaders cannot be translated yet. What it draws is missing; nothing seen so far lacks it.
- Windows does not know the program's publisher, so SmartScreen may warn at the first start.
