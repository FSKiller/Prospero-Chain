#!/usr/bin/env bash
# Emit the pinned PS5 RADV link recipe as NUL-delimited arguments for try_link.py.
# The current SDK already contains the emulated TLS bridge, so omit the
# reference recipe's compatibility object to avoid a duplicate definition.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
workspace=$(cd -- "$root/.." && pwd)
sdk="$root/toolchain/ps5-sdk"
radv="$workspace/ps5-plume-triangle-reference/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
source "$workspace/ps5-plume-triangle-reference/tools/radv-link.sh"
PS5_CLANG=clang-18 radv_link_recipe "$root" "$sdk" "$radv"
printf '%s\0' "${radv_link_flags[@]}"
printf '%s\0' __RADV_INPUTS__
for input in "${radv_link_inputs[@]}"; do
    [[ $input == "$root/build/ps5-emutls-cxa.o" ]] || printf '%s\0' "$input"
done
