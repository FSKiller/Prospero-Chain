#!/usr/bin/env bash
# Build a private PS5 title from the owner's extracted Astral Chain 1.0.1 files.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
reference="$root/../ps5-plume-triangle-reference"
sdk="$root/toolchain/ps5-sdk"
out="$root/build/ps5"
game="$out/runtime-game"
deps="$out/deps"
headers="$reference/thirdparty/plume/contrib"
native="$reference/tooling/native"
cd "$root"

test -x "$sdk/bin/prospero-lld" || { echo 'Run ps5/setup_sdk.sh first' >&2; exit 2; }
test -x "$native/ps5-native-tool" || { echo 'Build the sibling ps5-plume-triangle-reference first' >&2; exit 2; }
test -s "$root/generated/v101/layout.h" || { echo 'Run recomp/gen.py for v101 first' >&2; exit 2; }
test -s "$root/build/extracted/v101/romfs/romfs.bin" || { echo 'Run tools/extract.py first' >&2; exit 2; }
test -s "$deps/zstd-src/lib/zstd.h" || { echo 'Fetch pinned Zstd v1.5.5 under build/ps5/deps/zstd-src' >&2; exit 2; }
test -s "$deps/opus-src/include/opus.h" || { echo 'Fetch Opus v1.5.2 under build/ps5/deps/opus-src' >&2; exit 2; }
test "$(git -C "$reference" rev-parse HEAD)" = d54d9adb084bc038023ec4d8bbd8a4ba23f5880d || {
    echo 'ps5-plume-triangle-reference is not at the tested revision' >&2; exit 2;
}

python3 ps5/build_zstd.py
python3 ps5/build_opus.py
python3 ps5/gen_modules.py
python3 tools/romfs_index.py --romfs build/extracted/v101/romfs --out "$game"
python3 tools/ffx_sdk.py --out "$out/fsr3"
python3 ps5/build_gamecode.py --sdk "$sdk" --jobs "${JOBS:-4}"
python3 ps5/check_runtime.py --sdk "$sdk" --generated generated/v101 \
    --objects "$out/runtime-objects" --out "$out/runtime-object-check.json" --jobs "${JOBS:-4}"

common=(-target x86_64-sie-ps5 -isysroot "$sdk" -isystem "$sdk/target/include"
    -std=gnu11 -O1 -fPIC -fno-stack-protector -femulated-tls
    -fdenormal-fp-math=ieee -DVK_NO_PROTOTYPES -I runtime -I generated/v101
    -I "$game" -I "$deps/zstd-src/lib" -I "$deps/opus-src/include"
    -I "$headers/Vulkan-Headers/include" -I "$headers/VulkanMemoryAllocator/include"
    -I "$headers/volk")
for source in romfs patches ov_zstd camera_speed resolution; do
    clang-18 "${common[@]}" -c "runtime/$source.c" -o "$game/$source.o"
done
clang-18 "${common[@]}" -c "$game/modules.c" -o "$game/modules.o"
clang-18 "${common[@]}" -c "$headers/volk/volk.c" -o "$out/runtime-objects/volk.o"
mkdir -p "$out/runtime-objects/runtime"
clang++-18 -target x86_64-sie-ps5 -isysroot "$sdk" \
    -isystem "$sdk/target/include/c++/v1" -isystem "$sdk/target/include" \
    -std=c++17 -O1 -fPIC -fno-stack-protector -femulated-tls \
    -I "$headers/Vulkan-Headers/include" -I "$headers/VulkanMemoryAllocator/include" \
    -I "$headers/volk" -c runtime/vk_vma.cpp -o "$out/runtime-objects/runtime/vk_vma.o"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$reference/tooling/prospero-clang18" \
    -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$out/crt.o"
python3 ps5/build_platform.py
python3 ps5/build_audio.py
python3 ps5/build_input.py
python3 ps5/build_menu.py
python3 ps5/link_audit.py
bash ps5/build_sparse_memory_gate.sh guest
python3 ps5/stage_title.py
