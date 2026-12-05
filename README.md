# Astral Chain Recomp

**Astral Chain Recomp** is a static recompilation of *Astral Chain* (Nintendo Switch, 2019) into a native x86-64
application for Windows, with an experimental PlayStation 5 homebrew port, built on the pipeline of [TotK Recomp](https://github.com/valentderah/totk-pc-recomp)
([docs/architecture.md](docs/architecture.md)).

> [!IMPORTANT]
> **No game files are included.** You need your own legally obtained copy of *Astral Chain*, dumped from your own
> console: the base game (version 1.0.0) and the 1.0.1 update. Instructions for obtaining those files will not be
> provided.
>
> The game is built from your files on your machine, so the result contains the game. It is for your own use. Do not
> share it.

Special thanks to [@capibawa](https://github.com/capibawa) for their multiple contributions, the list is very long but it does include performances, code review, timing correctness, visuals, HDR and upscaling

## Status

The Windows status and features below describe the PC release. The PS5 port has reached gameplay on a real console, with native controller input, audio, settings, and character-name entry. It still has scene-dependent frame drops and incomplete shader-variant coverage. Frame generation is not part of the PS5 build. See [PS5 build and installation](docs/building-ps5.md) for the exact source-build steps and limitations.

The game is playable from the title screen to credits. The port has no known gameplay issue, including correct timings at 60FPS (perfect dodge, assault attack, 360 spin and so on) and no known visual issues. People enjoy this port for it's stutter-free experience, visuals, no audio desync (since 1.13.0 port's update) and good performances. The project goal is to make people discover this hidden gem from Platinum Games.

Report problems as issues, following [CONTRIBUTING.md](CONTRIBUTING.md).

## Features

- Native code, not emulation. It already runs on very old systems;
- Externally tested (Reddit, YouTube, ...): playable from intro to credits.
- [Flat 60FPS on Steam Deck](https://steamdeckhq.com/news/astral-chains-pc-port-60-fps-on-steam-deck/)
- HDR output (HDR10), with separate brightness for the game and the HUD
- Temporal upscaling and anti-aliasing for the 3D scene up to 4K, from native (DLAA / Native AA) to Ultra Performance: NVIDIA
  DLSS on RTX cards (with `nvngx_dlss.dll` next to `astralchain.exe`), Intel XeSS on most recent GPUs, AMD FSR 3 on any
  GPU;
- Anisotropic texture filtering up to 16x, for sharp ground into the distance
- Low latency mode: NVIDIA Reflex or AMD Anti-Lag 2 where the driver offers them, the port's own frame timing on any
  other GPU (Intel, Steam Deck); about a third less time from the controller to the screen at 60 fps, half at 30
- In-game settings menu (F1), performance overlay (F10)
- No-HUD mode for screenshots and videos: F12 (or the menu's Game tab) hides the gauges, map, prompts and markers
  during play and shows them again; the menus stay
- Setup and in-game menu in English, Russian, Brazilian Portuguese and Simplified Chinese
- Keyboard, mouse and gamepad, with remapping, rumble and gyro
- Optional Xbox and PlayStation button prompts when you supply the corresponding controller UI mods separately
- Shaders prepared at install instead of during play
- Ultrawide - From 16:10 to 48:9
- Ambient Occlusion, and at its top level bounced light: lit surfaces brighten and tint what faces them

## Installing

Download `Astral Chain-Setup-<version>-windows.zip` from [Releases](../../releases), unpack it anywhere and start
`Astral Chain-Setup.exe`. It asks for:

- your own copy of the base game (version 1.0.0, XCI or NSP) and of the 1.0.1 update (NSP);
- the game language and the folder to install into.

It then extracts the game's data, merges the update into it, lifts the game's code to C, and builds `astralchain.exe` on
your machine: about a minute on a fast CPU, a few minutes on a slow one, about 14 GB for the installed folder and about
11 GB of temporary space while the update is merged. The setup carries no game data and no code derived from the game.

You need Windows 10 or 11 on x86-64 (SSE4.2 at least) and a Vulkan 1.3 graphics card. The exe is unsigned, so
SmartScreen warns on the first start.

## Credits

Astral Chain Recomp builds on the pipeline of [TotK Recomp](https://github.com/valentderah/totk-pc-recomp), which
supplied the lifter, the runtime, the graphics translation, the installer and most of the documentation this port
started from. What was taken from each project, with its license, is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

- [TotK Recomp](https://github.com/valentderah/totk-pc-recomp)
- [LAS Recomp](https://github.com/peiikai/LASRecomp)
- [MacNativeGames](https://github.com/ly05010419/MacNativeGames)
- [nxnative](https://github.com/seedds/nxnative)
- [Ryujinx](https://github.com/Ryujinx/Ryujinx)
- [deko3d](https://github.com/devkitPro/deko3d)
- [SDL 3](https://libsdl.org), [Dear ImGui](https://github.com/ocornut/imgui), [AMD FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR), [AMD FSR 3](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK), [Intel XeSS](https://github.com/intel/xess), [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator), [libopus](https://opus-codec.org), [Zstandard](https://github.com/facebook/zstd)
- [Switchbrew](https://switchbrew.org) and the Switch homebrew community

## License

Most project code is under the [MIT License](LICENSE). PS5 files carrying
`SPDX-License-Identifier: GPL-3.0-or-later` retain that license; its text is in
[LICENSE-GPL-3.0](LICENSE-GPL-3.0). Other third-party code keeps its own terms
([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). These licenses grant no rights to the game.

Astral Chain Recomp is an independent, non-commercial fan project, not affiliated with or endorsed by Nintendo.
*Astral Chain*, *PlatinumGames* and *Nintendo Switch* are trademarks of their respective owners.

## Building from source

Build the PC version using [docs/building.md](docs/building.md), or the PS5 homebrew version using
[docs/building-ps5.md](docs/building-ps5.md). Game-derived outputs stay under ignored `build/` and `generated/`.
Run `python tools/check_content.py` before a commit. Never publish a built title or extracted game data.

For PS5, after setting up the tools and your own 1.0.0 base game plus 1.0.1 update as described in the linked guides, the build sequence is:

```powershell
# PowerShell: extract and lift the owner's game
.venv\Scripts\python tools\extract.py
.venv\Scripts\python recomp\gen.py --exefs build\extracted\v101\exefs --out generated\v101 --patches recomp\patches-v101.txt --version v101
```

```bash
# Linux or WSL, in the same checkout: install the pinned SDK and build the private PS5 title
bash ps5/setup_sdk.sh
JOBS=4 bash ps5/build_release.sh
```

The PS5 guide lists the pinned sibling repositories, Zstd and Opus source checkouts, shader preparation, output paths, and console installation layout required by those commands.
