#!/usr/bin/env bash
# Build a redistributable PS5 setup title. This does not read or package game files.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
reference="$root/../ps5-plume-triangle-reference"
sdk="${PS5_SDK_PATH:-$root/toolchain/ps5-sdk}"
native="$reference/tooling/native"
cc="$reference/tooling/prospero-clang18"
tool="$native/ps5-native-tool"
libc="$reference/runtime/libc.prx"
out="$root/build/ps5/store-shell"
title="$out/PPSA99813"

test -x "$sdk/bin/prospero-lld" || { echo 'Missing PS5 SDK; see docs/building-ps5.md' >&2; exit 2; }
test -x "$tool" && test -s "$libc" || { echo 'Build ps5-plume-triangle-reference first' >&2; exit 2; }
test -s "$root/sce_sys/icon0.png" || { echo 'Run python3 tools/make_store_icon.py first' >&2; exit 2; }

python3 - "$root/sce_sys/param.json" <<'PY'
import json, sys
p = json.load(open(sys.argv[1], encoding='utf-8'))
assert p['titleId'] == 'PPSA99813'
assert p['titleId'] in p['contentId'] and len(p['contentId']) == 36
PY

mkdir -p "$out" "$title/sce_sys" "$title/sce_module"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c++20 -O2 \
    -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$out/crt.o"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c11 -O2 -Wall -Wextra -Werror \
    -c "$root/ps5/store_shell.c" -o "$out/main.o"
"$sdk/bin/prospero-lld" -T "$native/ps5-pie.ld" -e _start \
    --no-dynamic-linker -o "$out/store_shell.elf" \
    "$out/crt.o" "$out/main.o" "$sdk/target/lib/libps5platform.a" \
    --as-needed "$sdk"/target/lib/*.so
"$tool" link --in "$out/store_shell.elf" --out "$out/eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
cp "$root/sce_sys/param.json" "$title/sce_sys/param.json"
cp "$root/sce_sys/icon0.png" "$title/sce_sys/icon0.png"
cp "$libc" "$title/sce_module/libc.prx"
cp "$root/ps5/STORE-SETUP.txt" "$title/SETUP.txt"
mkdir -p "$title/LICENSES"
cp "$root/LICENSE-GPL-3.0" "$title/LICENSES/GPL-3.0.txt"
cp "$root/THIRD_PARTY_NOTICES.md" "$title/LICENSES/THIRD_PARTY_NOTICES.md"
"$tool" self --inspect --file "$title/eboot.bin" > "$out/self-inspect.txt"
python3 "$root/ps5/package_store_shell.py" "$title" "$out/Prospero-Chain-PS5-01.000.001.zip"
