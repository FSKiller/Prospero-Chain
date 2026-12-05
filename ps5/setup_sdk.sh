#!/usr/bin/env bash
# Install the pinned public PS5 payload SDK into this checkout's ignored toolchain/.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
reference="$root/../ps5-sdk-reference"
revision=3345cde7441f2d5f5432dd6d4f494cacbc974e28
source_tree="$root/toolchain/ps5-sdk-source"
sdk="$root/toolchain/ps5-sdk"
cache="$root/toolchain/ps5-cache"

[[ -d "$reference/.git" ]] || { echo "missing PS5 SDK source: $reference" >&2; exit 2; }
[[ $(git -C "$reference" rev-parse HEAD) == "$revision" ]] || {
    echo "PS5 SDK source is not the pinned revision $revision" >&2; exit 2;
}
if [[ ! -f "$source_tree/.source-revision" ]]; then
    mkdir -p "$source_tree"
    [[ -z $(find "$source_tree" -mindepth 1 -maxdepth 1 -print -quit) ]] || {
        echo "source export directory is not empty: $source_tree" >&2; exit 2;
    }
    git -C "$reference" archive "$revision" | tar -x -C "$source_tree"
    printf '%s\n' "$revision" > "$source_tree/.source-revision"
fi
[[ $(<"$source_tree/.source-revision") == "$revision" ]] || {
    echo "source export has another revision: $source_tree" >&2; exit 2;
}
mkdir -p "$cache"
bash "$source_tree/platform/tools/setup-sdk.sh" "$sdk" "$revision" "$cache"
[[ -f "$sdk/.ps5-sdk-revision" && -f "$sdk/bin/prospero-lld" ]] || {
    echo "PS5 SDK installation incomplete: $sdk" >&2; exit 2;
}
printf '%s\n' "$sdk"
