#!/usr/bin/env bash
set -euo pipefail

echo 'Disabled: the previous memory probe caused a full PS5 system crash. Do not rebuild or launch it.' >&2
exit 1

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
workspace=$(cd -- "$root/.." && pwd)
sdk="$root/toolchain/ps5-sdk"
tool="$workspace/ps5-plume-triangle-reference/tooling/native/ps5-native-tool"
libc="$workspace/ps5-plume-triangle-reference/runtime/libc.prx"
out="$root/build/ps5"
title="$out/memory_probe_title/PPSA99984"

test -x "$sdk/bin/prospero-clang"
test -x "$tool"
test -s "$libc"
mkdir -p "$out" "$title/sce_sys" "$title/sce_module"

native="$workspace/ps5-plume-triangle-reference/tooling/native"
cc="$workspace/ps5-plume-triangle-reference/tooling/prospero-clang18"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c++20 -O2 \
    -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$out/memory_probe_crt.o"
PS5_PAYLOAD_SDK="$sdk" PS5_CLANG=clang-18 sh "$cc" -std=c11 -O2 \
    -I "$workspace/ps5-sdk-reference/platform/include" \
    -c "$root/ps5/memory_probe.c" -o "$out/memory_probe_main.o"
"$sdk/bin/prospero-lld" -T "$native/ps5-pie.ld" -e _start \
    --no-dynamic-linker -o "$out/memory_probe.elf" \
    "$out/memory_probe_crt.o" "$out/memory_probe_main.o" \
    "$sdk/target/lib/libps5platform.a" --as-needed "$sdk"/target/lib/*.so
"$tool" link --in "$out/memory_probe.elf" --out "$out/memory_probe.eboot.elf" \
    --stub-dir "$sdk/target/lib" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/memory_probe.eboot.elf" \
    --out "$title/eboot.bin" --magic 0x1D3D154F
cp "$root/ps5/memory_probe_param.json" "$title/sce_sys/param.json"
cp "$libc" "$title/sce_module/libc.prx"
"$tool" self --inspect --file "$title/eboot.bin"
printf 'Memory probe title: %s\n' "$title"
