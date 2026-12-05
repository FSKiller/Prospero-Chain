#!/usr/bin/env bash
# Build an isolated PS5 thread-redirection handshake test title.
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
platform="$root/build/ps5/platform"
builtins="$workspace/ps5-plume-triangle-reference/vendor/ps5/sdk/libclang_rt.builtins-x86_64.a"
out="$root/build/ps5/redirect_probe"
title="$out/PPSA99998"

test -x "$sdk/bin/prospero-lld"
test -x "$tool"
test -s "$libc"
test -s "$icon"
for object in ps5_intr ps5_signal ps5_memory ps5_core; do test -s "$platform/$object.o"; done
test -s "$builtins"
python3 - "$root/ps5/redirect_probe_param.json" <<'PY'
import json, sys
p = json.load(open(sys.argv[1], encoding="utf-8"))
assert p["titleId"] == "PPSA99998"
assert p["titleId"] in p["contentId"] and len(p["contentId"]) == 36
PY

mkdir -p "$out" "$title/sce_sys" "$title/sce_module"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c++20 -O2 \
    -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$out/crt.o"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c11 -O2 -Wall -Wextra -Werror \
    -femulated-tls -I "$root/runtime" \
    -c "$root/ps5/redirect_probe.c" -o "$out/main.o"
"$sdk/bin/prospero-lld" -T "$native/ps5-pie.ld" -e _start \
    --no-dynamic-linker -o "$out/redirect_probe.elf" \
    "$out/crt.o" "$out/main.o" "$platform/ps5_intr.o" \
    "$platform/ps5_signal.o" "$platform/ps5_memory.o" "$platform/ps5_core.o" \
    "$sdk/target/lib/libps5platform.a" "$builtins" \
    --as-needed "$sdk"/target/lib/*.so
"$tool" link --in "$out/redirect_probe.elf" --out "$out/eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
cp "$root/ps5/redirect_probe_param.json" "$title/sce_sys/param.json"
cp "$icon" "$title/sce_sys/icon0.png"
cp "$libc" "$title/sce_module/libc.prx"
"$tool" self --inspect --file "$title/eboot.bin" > "$out/self-inspect.txt"
sha256sum "$title/eboot.bin" > "$out/eboot.sha256"
python3 - "$title" "$out/Astral-Redirect-Probe-PPSA99998.zip" <<'PY'
from pathlib import Path
import sys, zipfile
title, output = map(Path, sys.argv[1:])
names = ("eboot.bin", "sce_sys/param.json", "sce_sys/icon0.png", "sce_module/libc.prx")
with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        archive.write(title / name, f"{title.name}/{name}")
PY
printf 'Redirect probe title: %s\n' "$title"
printf 'Copyable ZIP: %s\n' "$out/Astral-Redirect-Probe-PPSA99998.zip"
