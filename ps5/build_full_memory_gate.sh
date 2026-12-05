#!/usr/bin/env bash
# Link the real runtime through mem_init, then stop before game boot.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
echo "PPSA99806 is retired: its 64 GiB alias reservation shut down the owner's PS5." >&2
exit 1

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
workspace=$(cd -- "$root/.." && pwd)
sdk="$root/toolchain/ps5-sdk"
native="$workspace/ps5-plume-triangle-reference/tooling/native"
tool="$native/ps5-native-tool"
libc="$workspace/ps5-plume-triangle-reference/runtime/libc.prx"
icon="$workspace/ps5-plume-triangle-reference/sce_sys/icon0.png"
headers="$workspace/ps5-plume-triangle-reference/thirdparty/plume/contrib"
out="$root/build/ps5/full-memory-gate"
title="$out/PPSA99806"

test -x "$tool"
test -s "$libc"
test -s "$icon"
python3 - "$root/ps5/full_memory_param.json" <<'PY'
import json, sys
p = json.load(open(sys.argv[1], encoding='utf-8'))
assert p['titleId'] == 'PPSA99806'
assert p['titleId'] in p['contentId'] and len(p['contentId']) == 36
PY

mkdir -p "$out" "$title/sce_sys" "$title/sce_module"
common=( -target x86_64-sie-ps5 -isysroot "$sdk"
    -isystem "$sdk/target/include" -std=gnu11 -DVK_NO_PROTOTYPES
    -DASTRAL_PS5_MEM_STAGE -fdenormal-fp-math=ieee -femulated-tls
    -fPIC -march=x86-64-v3 -O1 -fno-stack-protector
    -I "$root/runtime" -I "$root/generated/v101"
    -I "$root/runtime/third_party/imgui"
    -I "$headers/Vulkan-Headers/include"
    -I "$headers/VulkanMemoryAllocator/include"
    -I "$headers/volk" )
clang-18 "${common[@]}" -c "$root/runtime/main.c" -o "$out/main.o"
clang-18 "${common[@]}" -c "$root/runtime/memory.c" -o "$out/memory.o"
python3 "$root/ps5/try_link.py" --main-object "$out/main.o" \
    --memory-object "$out/memory.o" --out "$out"
python3 - "$out/link-result.json" <<'PY'
import json, sys
assert json.load(open(sys.argv[1]))['exit_code'] == 0, 'full memory gate link failed'
PY
"$tool" link --in "$out/astralchain.elf" --out "$out/eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
cp "$root/ps5/full_memory_param.json" "$title/sce_sys/param.json"
cp "$icon" "$title/sce_sys/icon0.png"
cp "$libc" "$title/sce_module/libc.prx"
"$tool" self --inspect --file "$title/eboot.bin" > "$out/self-inspect.txt"
sha256sum "$title/eboot.bin" > "$out/eboot.sha256"
python3 - "$title" "$out/Astral-Full-Memory-Gate-PPSA99806.zip" <<'PY'
from pathlib import Path
import sys, zipfile
title, output = map(Path, sys.argv[1:])
names = ('eboot.bin', 'sce_sys/param.json', 'sce_sys/icon0.png', 'sce_module/libc.prx')
with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        archive.write(title / name, f'{title.name}/{name}')
PY
printf 'Full memory gate: %s\n' "$title"
printf 'Copyable ZIP: %s\n' "$out/Astral-Full-Memory-Gate-PPSA99806.zip"
