# PS5 store installation

The public ZIP is a **setup shell**, not a playable copy of *Astral Chain*. It installs a native PS5 title and displays the setup requirement. No game files, keys, or game-derived executable code are included.

1. Download the ZIP from [Prospero Chain releases](https://github.com/FSKiller/Prospero-Chain/releases). Extract it and copy its `PPSA99813/` folder to `/data/homebrew/` on your PS5. Your homebrew loader must support folder titles.
2. On your PC, use your own dumped base game and 1.0.1 update and follow [the PS5 build guide](building-ps5.md). The build creates `build/ps5/release/PPSA99813/` with your private eboot, ExeFS, RomFS, index, and title files.
3. Stop Prospero Chain. Copy **the contents** of that private folder over `/data/homebrew/PPSA99813/`, replacing the shell `eboot.bin`. Keep the private output off public repositories and release pages.
4. Start the title. Mutable files such as logs, settings, mods and shader data go under `/data/AstralChain/`.

If the setup notice still appears, the private `eboot.bin` was not copied to the right folder. A store update may replace that eboot with the public shell; rebuild and recopy your private output from the matching source version. Game saves are separate from the title folder.

The port is experimental. Busy scenes may dip below 60 FPS and new shader variants may stutter. The public shell does not download the game or run a recompilation on the PS5.
