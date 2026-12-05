#!/usr/bin/env bash
# Build staged PS5 diagnostics or the current guest executable.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
workspace=$(cd -- "$root/.." && pwd)
sdk="$root/toolchain/ps5-sdk"
native="$workspace/ps5-plume-triangle-reference/tooling/native"
tool="$native/ps5-native-tool"
libc="$workspace/ps5-plume-triangle-reference/runtime/libc.prx"
icon="$workspace/ps5-plume-triangle-reference/sce_sys/icon0.png"
headers="$workspace/ps5-plume-triangle-reference/thirdparty/plume/contrib"
mode="${1:-init}"
case "$mode" in
    init)
        out="$root/build/ps5/sparse-memory-gate"
        id=PPSA99807
        param="$root/ps5/sparse_memory_param.json"
        zip=Astral-Sparse-Memory-Gate-PPSA99807.zip
        extra=() ;;
    touch)
        out="$root/build/ps5/alias-touch-gate"
        id=PPSA99808
        param="$root/ps5/alias_touch_param.json"
        zip=Astral-Alias-Touch-Gate-PPSA99808.zip
        extra=(-DASTRAL_PS5_ALIAS_TOUCH_STAGE) ;;
    files)
        out="$root/build/ps5/exefs-file-gate"
        id=PPSA99809
        param="$root/ps5/exefs_file_param.json"
        zip=Astral-ExeFS-File-Gate-PPSA99809.zip
        extra=(-DASTRAL_PS5_FILE_STAGE) ;;
    loader)
        out="$root/build/ps5/module-loader-gate"
        id=PPSA99810
        param="$root/ps5/module_loader_param.json"
        zip=Astral-Module-Loader-Gate-PPSA99810.zip
        extra=(-DASTRAL_PS5_LOADER_STAGE) ;;
    dispatch)
        out="$root/build/ps5/dispatch-gate"
        id=PPSA99811
        param="$root/ps5/dispatch_param.json"
        zip=Astral-Dispatch-Gate-PPSA99811.zip
        extra=(-DASTRAL_PS5_DISPATCH_STAGE) ;;
    preboot)
        out="$root/build/ps5/preboot-gate"
        id=PPSA99812
        param="$root/ps5/preboot_param.json"
        zip=Astral-Preboot-Gate-PPSA99812.zip
        extra=(-DASTRAL_PS5_PREBOOT_STAGE) ;;
    romfs)
        out="$root/build/ps5/romfs-gate"
        id=PPSA99813
        param="$root/ps5/romfs_param.json"
        zip=''
        extra=(-DASTRAL_PS5_ROMFS_STAGE) ;;
    guest)
        out="$root/build/ps5/guest-entry-update"
        id=PPSA99813
        param="$root/ps5/romfs_param.json"
        zip=''
        extra=(-DASTRAL_PS5_GUEST_STAGE) ;;
    *) echo 'usage: build_sparse_memory_gate.sh [init|touch|files|loader|dispatch|preboot|romfs|guest]' >&2; exit 2 ;;
esac
title="$out/$id"

test -x "$tool"
test -s "$libc"
test -s "$icon"
python3 - "$param" "$id" <<'PY'
import json, sys
p = json.load(open(sys.argv[1], encoding='utf-8'))
assert p['titleId'] == sys.argv[2]
assert p['titleId'] in p['contentId'] and len(p['contentId']) == 36
PY

mkdir -p "$out" "$title"
if [[ "$mode" != guest ]]; then mkdir -p "$title/sce_sys" "$title/sce_module"; fi
common=( -target x86_64-sie-ps5 -isysroot "$sdk"
    -isystem "$sdk/target/include" -std=gnu11 -DVK_NO_PROTOTYPES
    -DASTRAL_PS5_MEM_STAGE -DASTRAL_PS5_SPARSE_STAGE "${extra[@]}"
    -fdenormal-fp-math=ieee -femulated-tls
    -fPIC -march=x86-64-v3 -O1 -fno-stack-protector
    -I "$root/runtime" -I "$root/generated/v101"
    -I "$root/runtime/third_party/imgui"
    -I "$headers/Vulkan-Headers/include"
    -I "$headers/VulkanMemoryAllocator/include"
    -I "$headers/volk" )
clang-18 "${common[@]}" -c "$root/runtime/main.c" -o "$out/main.o"
clang-18 "${common[@]}" -c "$root/runtime/memory.c" -o "$out/memory.o"
link_args=(--main-object "$out/main.o" --memory-object "$out/memory.o")
if [[ "$id" == PPSA99810 ]]; then
    clang-18 "${common[@]}" -c "$root/runtime/loader.c" -o "$out/loader.o"
    link_args+=(--loader-object "$out/loader.o")
fi
if [[ "$mode" == preboot || "$mode" == guest ]]; then
    clang-18 "${common[@]}" -c "$root/runtime/boot.c" -o "$out/boot.o"
    link_args+=(--boot-object "$out/boot.o")
fi
if [[ "$mode" == guest ]]; then
    # The SDK snapshot lacks the CommonDialog import stub. Build only the
    # declared import; the native linker binds it to the system library.
    clang-18 -target x86_64-sie-ps5 -fPIC -c \
        "$root/ps5/stubs/libSceCommonDialog.c" -o "$out/libSceCommonDialog.o"
    ld.lld-18 -m elf_x86_64 -shared \
        -soname libSceCommonDialog.sprx -o "$sdk/target/lib/libSceCommonDialog.so" \
        "$out/libSceCommonDialog.o"
    clang-18 "${common[@]}" -c "$root/runtime/ui_text.c" -o "$out/ui_text.o"
    link_args+=(--ui-text-object "$out/ui_text.o")
    clang-18 "${common[@]}" -c "$root/runtime/swkbd.c" -o "$out/swkbd.o"
    link_args+=(--swkbd-object "$out/swkbd.o")
    clang-18 "${common[@]}" -c "$root/runtime/swkbd_sdl.c" -o "$out/swkbd_sdl.o"
    link_args+=(--swkbd-sdl-object "$out/swkbd_sdl.o")
    for source in gfx_shader vk_pipeline vk_device gfx_present; do
        clang-18 "${common[@]}" -c "$root/runtime/$source.c" -o "$out/$source.o"
        link_args+=("--${source//_/-}-object" "$out/$source.o")
    done
    # PS5 replay is CPU-bound in dense scenes. Texture freshness fingerprints
    # alone consume several milliseconds per frame; compile that hot path with
    # the same optimisation level as the command replay objects.
    for source in vk_texture vk_exec vk_exec_draw; do
        clang-18 "${common[@]}" -O2 -fno-strict-aliasing -c "$root/runtime/$source.c" -o "$out/$source.o"
        link_args+=("--${source//_/-}-object" "$out/$source.o")
    done
    clang-18 "${common[@]}" -c "$root/runtime/vk_lowlat.c" -o "$out/vk_lowlat.o"
    link_args+=(--vk-lowlat-object "$out/vk_lowlat.o")
    link_args+=(--runtime-objects "$root/build/ps5/runtime-objects")
    # Keep the active FSR 3 upscaler and the replay/present bridge in this build.
    test -s "$root/build/ps5/fsr3/fsr3_spv.h"
    clang-18 "${common[@]}" -I "$root/build/ps5/fsr3" \
        -c "$root/runtime/vk_fsr3.c" -o "$out/vk_fsr3.o"
    link_args+=(--fsr3-object "$out/vk_fsr3.o")
    for source in vk_dlaa vk_backend cfg; do
        clang-18 "${common[@]}" -c "$root/runtime/$source.c" -o "$out/$source.o"
        link_args+=("--${source//_/-}-object" "$out/$source.o")
    done
    link_args+=(--gamecode-archive "$root/build/ps5/gamecode/libastralchain_gamecode.a")
    python3 "$root/ps5/build_menu.py"
    # try_link.py uses build/ps5/input/input_ps5.o directly. Rebuild it so
    # controller fixes and diagnostics are present in every guest update.
    python3 "$root/ps5/build_input.py"
    python3 "$root/ps5/build_platform.py" --guest-stage --out "$out/platform"
    link_args+=(--platform-archive "$out/platform/libastralchain_platform.a")
    clang-18 "${common[@]}" -c "$root/runtime/hostfn.c" -o "$out/hostfn.o"
    link_args+=(--hostfn-object "$out/hostfn.o")
    clang-18 "${common[@]}" -c "$root/runtime/ov_system.c" -o "$out/ov_system.o"
    link_args+=(--ov-system-object "$out/ov_system.o")
    clang-18 "${common[@]}" -c "$root/runtime/frame_rate.c" -o "$out/frame_rate.o"
    link_args+=(--frame-rate-object "$out/frame_rate.o")
    clang-18 "${common[@]}" -c "$root/runtime/audren.c" -o "$out/audren.o"
    link_args+=(--audren-object "$out/audren.o")
    clang-18 "${common[@]}" -c "$root/runtime/ov_audout.c" -o "$out/ov_audout.o"
    link_args+=(--audout-object "$out/ov_audout.o")
    clang-18 "${common[@]}" -c "$root/runtime/kernel.c" -o "$out/kernel.o"
    link_args+=(--kernel-object "$out/kernel.o")
    clang-18 "${common[@]}" -c "$root/runtime/dispatch.c" -o "$out/dispatch.o"
    link_args+=(--dispatch-object "$out/dispatch.o")
    clang-18 "${common[@]}" -I "$root/build/ps5/runtime-game" \
        -I "$root/build/ps5/deps/zstd-src/lib" \
        -c "$root/runtime/romfs.c" -o "$out/romfs.o"
    link_args+=(--romfs-object "$out/romfs.o")
fi
python3 "$root/ps5/try_link.py" "${link_args[@]}" --out "$out"
python3 - "$out/link-result.json" <<'PY'
import json, sys
assert json.load(open(sys.argv[1]))['exit_code'] == 0, 'sparse memory gate link failed'
PY
"$tool" link --in "$out/astralchain.elf" --out "$out/eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
# The guest's mutable shader pack, identity, and preparation manifest are
# staged separately under /data/AstralChain, never in the title folder.
if [[ "$mode" == guest ]]; then
    rm -f -- "$title/ac_xlate.id" "$title/shader-cache/shader-cache.pack"
    rmdir -- "$title/shader-cache" 2>/dev/null || true
fi
if [[ "$mode" != guest ]]; then
    cp "$param" "$title/sce_sys/param.json"
    cp "$icon" "$title/sce_sys/icon0.png"
    cp "$libc" "$title/sce_module/libc.prx"
fi
if [[ "$mode" == files || "$mode" == loader || "$mode" == dispatch || "$mode" == preboot || "$mode" == romfs ]]; then
    mkdir -p "$title/exefs"
    python3 - "$root/build/ps5/runtime-game/modules.c" "$root/build/extracted/v101/exefs" "$title/exefs" <<'PY'
import hashlib, pathlib, re, shutil, sys
manifest, source, destination = map(pathlib.Path, sys.argv[1:])
entries = re.findall(r'\{"([^"/]+)", "([0-9a-f]{64})"\}', manifest.read_text())
assert len(entries) == 4, f'expected four ExeFS hashes, found {len(entries)}'
for name, expected in entries:
    data = (source / name).read_bytes()
    actual = hashlib.sha256(data).hexdigest()
    assert actual == expected, f'{name}: SHA-256 mismatch'
    shutil.copyfile(source / name, destination / name)
    assert hashlib.sha256((destination / name).read_bytes()).hexdigest() == expected
    print(f'ExeFS {name}: {len(data)} bytes, SHA-256 verified')
PY
fi
if [[ "$mode" == romfs ]]; then
    python3 - "$root/build/ps5/runtime-game/romfs_config.h" "$root/build/ps5/runtime-game/romfs-index.bin" "$root/build/extracted/v101/romfs/romfs.bin" "$title" <<'PY'
import hashlib, os, pathlib, re, shutil, sys
config, index, image, title = map(pathlib.Path, sys.argv[1:])
text = config.read_text()
size = int(re.search(r'#define ROMFS_IMAGE_SIZE (\d+)ull', text).group(1))
index_hash = re.search(r'#define ROMFS_INDEX_SHA256 "([0-9a-f]{64})"', text).group(1)
assert image.stat().st_size == size
assert hashlib.sha256(index.read_bytes()).hexdigest() == index_hash
shutil.copyfile(index, title / 'romfs-index.bin')
(title / 'romfs').mkdir(exist_ok=True)
target = title / 'romfs/romfs.bin'
if target.exists():
    assert os.path.samefile(image, target), 'existing RomFS file differs from verified source'
else:
    os.link(image, target)
assert os.path.samefile(image, target)
print(f'RomFS: {size} bytes linked into title folder; index SHA-256 verified')
PY
fi
"$tool" self --inspect --file "$title/eboot.bin" > "$out/self-inspect.txt"
sha256sum "$title/eboot.bin" > "$out/eboot.sha256"
if [[ -n "$zip" ]]; then
python3 - "$title" "$out/$zip" <<'PY'
from pathlib import Path
import sys, zipfile
title, output = map(Path, sys.argv[1:])
names = ['eboot.bin', 'sce_sys/param.json', 'sce_sys/icon0.png', 'sce_module/libc.prx']
if (title / 'exefs').is_dir():
    names.extend(f'exefs/{name}' for name in ('main', 'main.npdm', 'rtld', 'sdk'))
with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        archive.write(title / name, f'{title.name}/{name}')
PY
fi
printf 'Staged title folder: %s\n' "$title"
if [[ -n "$zip" ]]; then printf 'Copyable ZIP: %s\n' "$out/$zip"; fi
