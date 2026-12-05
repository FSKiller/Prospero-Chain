# Building the PS5 homebrew port

This builds an **experimental** PS5 title (`PPSA99813`) from your own Astral Chain 1.0.0 base game and 1.0.1 update. The generated C, RomFS, ExeFS, shader cache, and signed title contain or derive from game data. They stay in ignored local directories and must not be committed or shared. The repository does not include them, console keys, the PS5 SDK, or RADV.

The PS5 port has reached gameplay on a real console. Its shader cache covers prepared and captured variants, not every possible shader binding. New areas may still produce misses or stutter. Performance varies by scene and resolution; 60 FPS is not guaranteed. PS5 frame generation was removed after visual instability and frame-time regressions. The FSR 3 **upscaler** is a separate feature.

## Host requirements

- An x86-64 Linux host (or Windows with an installed WSL Linux distribution) for the PS5 cross build; Python 3, Git, Clang/Clang++ 18, LLD 18, CMake, Ninja, GNU Make, `sha256sum`, `glslangValidator`, and `spirv-val`.
- .NET 10 SDK and the project Python requirements for extraction, lifting, and the optional offline shader translator. The [PC build guide](building.md) covers those tools and the private `config.local.toml` file.
- A local checkout of [Nazky/ps5-plume-triangle](https://github.com/Nazky/ps5-plume-triangle) at `d54d9adb084bc038023ec4d8bbd8a4ba23f5880d`, in `../ps5-plume-triangle-reference`. Build its native tooling, `runtime/libc.prx`, headers, and PS5 RADV archive following its README (`make`). The PS5 link uses its `tools/radv-link.sh` recipe.
- A local checkout of [mihawk-99/PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK) at `3345cde7441f2d5f5432dd6d4f494cacbc974e28`, in `../ps5-sdk-reference`. `ps5/setup_sdk.sh` installs it into ignored `toolchain/ps5-sdk`.
- [Zstandard v1.5.5](https://github.com/facebook/zstd) at `63779c798237346c2b245c546c40b72a5a5913fe` in ignored `build/ps5/deps/zstd-src`, and [Opus v1.5.2](https://github.com/xiph/opus) at `ddbe48383984d56acd9e1ab6a090c54ca6b735a6` in ignored `build/ps5/deps/opus-src`. The build scripts check these revisions. `tools/ffx_sdk.py` fetches the pinned FSR 3 upscaler shaders into ignored `toolchain/`.

Use the same repository tree for extraction and the PS5 build. A fresh tree needs the private extraction and lift steps; an existing PC build may already have their outputs.

## 1. Extract and lift the game

From the repository root, configure the owned base game, 1.0.1 update, and keys in ignored `config.local.toml` as described in [building.md](building.md). Then run the extraction and lift:

```powershell
uv venv --python 3.12 .venv
uv pip install --python .venv/Scripts/python.exe -r tools/requirements.txt
.venv\Scripts\python tools\extract.py
.venv\Scripts\python recomp\gen.py --exefs build\extracted\v101\exefs --out generated\v101 --patches recomp\patches-v101.txt --version v101
```

These commands run in PowerShell with the Windows extraction tools described in the PC guide. The PS5 cross build below runs from Linux in the same checkout. If extraction uses a custom `[work] dir`, make `build/extracted/v101` point at the verified extraction before running the PS5 build.

## 2. Prepare the PS5 dependencies

In Linux, place the pinned sibling checkouts as described above, then build the reference's native tooling and install the pinned SDK:

```bash
cd ../ps5-plume-triangle-reference
make
cd ../astral-chain-pc-recomp
bash ps5/setup_sdk.sh
mkdir -p build/ps5/deps
git clone https://github.com/facebook/zstd.git build/ps5/deps/zstd-src
git -C build/ps5/deps/zstd-src checkout 63779c798237346c2b245c546c40b72a5a5913fe
git clone https://github.com/xiph/opus.git build/ps5/deps/opus-src
git -C build/ps5/deps/opus-src checkout ddbe48383984d56acd9e1ab6a090c54ca6b735a6
```

Clone and check out the two sibling references at the revisions above before this step. Do not copy their build products into Git. To prepare shaders offline, also build the Linux translator with `python3 tools/build_xlate.py` after installing .NET 10 and the Python requirements. Its Linux output is `build/xlate/ac_xlate` and `build/xlate/ac_xlate.id`.

## 3. Cross compile and stage the title

From the repository root in Linux:

```bash
JOBS=4 bash ps5/build_release.sh
```

The script builds Zstd, Opus, the generated guest-code archive, runtime, Vulkan bridge, input, audio, menu, and PS5 platform objects. It links and signs `build/ps5/guest-entry-update/PPSA99813/eboot.bin`, then stages a private title at `build/ps5/release/PPSA99813/`. `ps5/stage_title.py --icon /path/to/your/icon0.png` can replace the default reference icon in that staged title. It does not convert JPEGs; the supplied icon must already be a suitable PNG.

Copy the contents of `build/ps5/release/PPSA99813/` to `/data/homebrew/PPSA99813/` on the console while the title is stopped. This title directory contains immutable game files (`eboot.bin`, ExeFS, RomFS, `sce_sys`, `sce_module`, and `romfs-index.bin`). Do not distribute it.

## 4. Prepare mutable shader data

The runtime writes logs, settings, mods, and shader data under `/data/AstralChain/`, outside the title directory. Build the offline translator and a default shader pack on the same host if you want a seed cache:

```bash
python3 ps5/prepare_shader_cache.py --out build/ps5/default-shader-cache-ps5 \
  --float64 1 --sbuf-align 0 --subgroups 64 32 32 --gather-bits 8
python3 tools/pack_shader_cache.py build/ps5/default-shader-cache-ps5/shader-cache
```

Copy `build/ps5/default-shader-cache-ps5/ac_xlate.id` to `/data/AstralChain/ac_xlate.id` and the pack to `/data/AstralChain/shader-cache/shader-cache.pack`. The host-capability values above were measured on one tested PS5; if your runtime reports a different profile, the pack must be rebuilt with that profile. Captured misses can be folded in with `python3 ps5/prepare_captured_shaders.py /path/to/misses --cache build/ps5/default-shader-cache-ps5/shader-cache`, then recopy the pack. This is a cache-seeding process, not proof of complete shader coverage.

The game creates `/data/AstralChain/logs/astral_guest_stage.txt` and other mutable data on launch. Keep `/data/homebrew/PPSA99813/` for the installed game files.

## Checks and limitations

Before committing source changes, run `python tools/check_content.py`, `git diff --check`, and the relevant Python and shell syntax checks. The one-command build was verified in Ubuntu WSL on 2026-12-04 after moving aside the prior PS5 output directories: the generated code and runtime compiled, the link reported zero undefined symbols, the signed eboot passed integrity inspection, and the private title was staged. That eboot was deployed to a PS5 and completed a roughly three-minute gameplay run without a crash or reported shader failure. This verifies the tested host and console configuration, not every machine or game area.
