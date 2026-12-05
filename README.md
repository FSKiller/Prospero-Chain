# Prospero Chain

**Prospero Chain** is an experimental PlayStation 5 homebrew source port of *Astral Chain*. It statically recompiles the Nintendo Switch game code for the PS5 and runs the game through a native runtime and Vulkan translation layer.

This project is a PS5 port of [Astral Chain Recomp](https://github.com/captainj-sparrow/astral-chain-pc-recomp), the original PC recompilation by [@captainj-sparrow](https://github.com/captainj-sparrow). The PC project provides the recompilation pipeline and runtime that this port adapts for the PS5.

> [!IMPORTANT]
> This repository contains source code and a clean PS5 setup shell. It does not include game files, console keys, the PS5 SDK, a shader cache, or a playable built title. You need your own legally obtained *Astral Chain* base game (1.0.0) and update (1.0.1), dumped from your own console. The private title you build contains game data; keep it private and do not distribute it.

## Status

The PS5 port reaches gameplay on a real console. Controller input, audio, settings, and character-name entry work. A clean source build was deployed and ran for roughly three minutes without a crash or reported shader failure. Performance varies by scene and resolution: busy city areas can drop below 60 FPS, and uncached shader variants may still cause stutter. Frame generation was removed after visual instability; the FSR 3 upscaler is a separate feature.

This is an experimental homebrew port, not a finished or officially supported PS5 release.

## Install the clean store package

The [PS5 store release](https://github.com/FSKiller/Prospero-Chain/releases) is a small, native setup shell. Its ZIP contains `PPSA99813/eboot.bin`, `sce_sys/`, `sce_module/`, and `SETUP.txt`; it does not play the game by itself. Copy the extracted `PPSA99813/` folder to `/data/homebrew/` on a jailbroken PS5. Launching the shell displays the next step.

To play, complete the private PC build below, stop the title, then copy everything from `build/ps5/release/PPSA99813/` into `/data/homebrew/PPSA99813/`. This replaces the shell eboot and adds the owner-built code and game files. A later store update may replace the eboot with the clean shell again; rebuild and copy the matching private output after updating. See [store installation details](docs/store-install.md).

## Build for PS5

Follow the [PS5 build guide](docs/building-ps5.md) for the complete requirements, pinned dependency revisions, shader preparation, and installation layout. In brief:

1. Configure your own game files and keys in ignored `config.local.toml` as described in the guide.
2. Extract the 1.0.1 game data and lift its code on the host:

   ```powershell
   .venv\Scripts\python tools\extract.py
   .venv\Scripts\python recomp\gen.py --exefs build\extracted\v101\exefs --out generated\v101 --patches recomp\patches-v101.txt --version v101
   ```

3. Prepare the pinned PS5 SDK and reference checkout, then cross-compile from Linux or WSL in the same repository tree:

   ```bash
   bash ps5/setup_sdk.sh
   JOBS=4 bash ps5/build_release.sh
   ```

4. With the title stopped, copy the private output from `build/ps5/release/PPSA99813/` to `/data/homebrew/PPSA99813/` on your PS5. The guide explains how to seed the optional shader cache.

Logs, settings, mods, and shader data belong under `/data/AstralChain/`. The installed title directory holds the game files. Never commit or publish either the extracted data or the built title. Run `python tools/check_content.py` before every source commit.

## Credits and licenses

Original PC recompilation: [Astral Chain Recomp by @captainj-sparrow](https://github.com/captainj-sparrow/astral-chain-pc-recomp). This PS5 port adapts that project, which builds on the [TotK Recomp](https://github.com/valentderah/totk-pc-recomp) pipeline and work from other open-source projects. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) records their sources and licenses. Thanks to [@capibawa](https://github.com/capibawa) for contributions to performance, timing, visuals, HDR, and upscaling.

Most project code is under the [MIT License](LICENSE). PS5 files marked `SPDX-License-Identifier: GPL-3.0-or-later` retain that license; its text is in [LICENSE-GPL-3.0](LICENSE-GPL-3.0). Third-party code retains its own terms. None of these licenses grants rights to the game.

Prospero Chain is an independent, non-commercial fan project and is not affiliated with or endorsed by Nintendo or PlatinumGames. *Astral Chain*, *PlatinumGames*, and *Nintendo Switch* are trademarks of their respective owners.
