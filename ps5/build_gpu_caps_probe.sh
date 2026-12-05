#!/usr/bin/env bash
# Build a game-free RADV capability query. It does not render or start the game.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
workspace=$(cd -- "$root/.." && pwd)
sdk="$root/toolchain/ps5-sdk"
native="$workspace/ps5-plume-triangle-reference/tooling/native"
cc="$workspace/ps5-plume-triangle-reference/tooling/prospero-clang18"
tool="$native/ps5-native-tool"
libc="$workspace/ps5-plume-triangle-reference/runtime/libc.prx"
icon="$workspace/ps5-plume-triangle-reference/sce_sys/icon0.png"
vkh="$workspace/ps5-plume-triangle-reference/thirdparty/plume/contrib/Vulkan-Headers/include"
radv="$workspace/ps5-plume-triangle-reference/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
builtins="$workspace/ps5-plume-triangle-reference/vendor/ps5/sdk/libclang_rt.builtins-x86_64.a"
out="$root/build/ps5/gpu_caps_probe"
title="$out/PPSA99804"

test -x "$tool"
test -s "$radv"
test -s "$libc"
test -s "$icon"
test -s "$builtins"
test -s "$root/build/ps5/platform/ps5_libc_compat.o"
python3 - "$root/ps5/gpu_caps_probe_param.json" <<'PY'
import json, sys
p = json.load(open(sys.argv[1], encoding='utf-8'))
assert p['titleId'] == 'PPSA99804'
assert p['titleId'] in p['contentId'] and len(p['contentId']) == 36
PY
mkdir -p "$out" "$title/sce_sys" "$title/sce_module"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c++20 -O2 \
    -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$out/crt.o"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c11 -O1 -Wall -Wextra -Werror \
    -femulated-tls -DVK_NO_PROTOTYPES -I "$vkh" \
    -c "$root/ps5/gpu_caps_probe.c" -o "$out/main.o"
source "$workspace/ps5-plume-triangle-reference/tools/radv-link.sh"
PS5_CLANG=clang-18 radv_link_recipe "$root" "$sdk" "$radv"
# This SDK already supplies the emulated TLS and C++ destructor bridge in
# libps5platform.a; the reference's compatibility object duplicates it.
link_inputs=()
for input in "${radv_link_inputs[@]}"; do
    [[ $input == "$root/build/ps5-emutls-cxa.o" ]] || link_inputs+=("$input")
done
"$sdk/bin/prospero-lld" -T "$root/ps5/astral-pie.ld" -e _start \
    --exclude-libs=ALL --version-script "$root/ps5/no-exports.map" \
    "${radv_link_flags[@]}" -o "$out/gpu_caps_probe.elf" \
    "$out/crt.o" "$out/main.o" "${link_inputs[@]}" \
    --as-needed "$sdk"/target/lib/*.so
"$tool" link --in "$out/gpu_caps_probe.elf" --out "$out/eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
cp "$root/ps5/gpu_caps_probe_param.json" "$title/sce_sys/param.json"
cp "$icon" "$title/sce_sys/icon0.png"
cp "$libc" "$title/sce_module/libc.prx"
"$tool" self --inspect --file "$title/eboot.bin" > "$out/self-inspect.txt"
sha256sum "$title/eboot.bin" > "$out/eboot.sha256"
python3 - "$title" "$out/Astral-GPU-Caps-Probe-PPSA99804.zip" <<'PY'
from pathlib import Path
import sys, zipfile
title, output = map(Path, sys.argv[1:])
names = ('eboot.bin', 'sce_sys/param.json', 'sce_sys/icon0.png', 'sce_module/libc.prx')
with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        archive.write(title / name, f'{title.name}/{name}')
PY
printf 'GPU caps title: %s\n' "$title"
printf 'Copyable ZIP: %s\n' "$out/Astral-GPU-Caps-Probe-PPSA99804.zip"
