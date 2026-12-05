# PS5 homebrew source

Start with [the PS5 build guide](../docs/building-ps5.md). `build_release.sh` is the current private title build entry point; `stage_title.py` assembles the title from the freshly linked executable and the owner's verified game extraction. The other `build_*probe.sh` scripts and `*_probe.c` files are development diagnostics, not release components.

No extracted game files, console keys, compiled title, shader pack, or local test logs belong in Git. These are kept in ignored `build/`, `generated/`, `toolchain/`, and `ps5/test-logs/` directories. PS5 diagnostic notes from the development process are kept locally under ignored `notes/ps5-diagnostics/`.
