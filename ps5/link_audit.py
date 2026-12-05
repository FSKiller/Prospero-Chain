"""Inventory unresolved symbols in the current partial PS5 object set.

This is a static symbol audit, not a link or a runnable title. SDK and third
party libraries are intentionally absent, so many external symbols remain.
"""

import argparse
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INSTALL = ("romfs.o", "patches.o", "ov_zstd.o", "modules.o")


def symbols(nm: Path, paths: list[Path]) -> tuple[set[str], set[str]]:
    result = subprocess.run([str(nm), "-P", "-g", *(str(p) for p in paths)],
                            check=True, text=True, capture_output=True)
    defined: set[str] = set()
    undefined: set[str] = set()
    for line in result.stdout.splitlines():
        parts = line.split()
        if len(parts) < 2 or len(parts[1]) != 1:
            continue
        name, kind = parts[:2]
        if kind == "U":
            undefined.add(name)
        elif kind.upper() in "TDBRGCSWVA":
            defined.add(name)
    return defined, undefined


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "toolchain/ps5-sdk")
    parser.add_argument("--out", type=Path, default=ROOT / "build/ps5/link-audit.json")
    args = parser.parse_args()
    record = json.loads((ROOT / "build/ps5/runtime-object-check.json").read_text())
    separately_linked = {"runtime/input_ps5.c", "runtime/ps5_audio.c",
                         "runtime/vk_fsr3_ps5.c", "runtime/vk_lowlat.c",
                         "runtime/audio_mixer.c", "runtime/ov_audout.c"}
    sources = [x["source"] for x in record if x["ok"] and
               "_probe" not in Path(x["source"]).stem and
               x["source"] != "runtime/platform/common.c" and
               x["source"] not in separately_linked]
    objects = [ROOT / "build/ps5/runtime-objects" / Path(s).with_suffix(".o")
               for s in sources]
    objects += [ROOT / "build/ps5/runtime-game" / name for name in INSTALL]
    objects += [ROOT / "build/ps5/platform/libastralchain_platform.a",
                ROOT / "build/ps5/gamecode/libastralchain_gamecode.a"]
    missing = [str(p) for p in objects if not p.is_file()]
    if missing:
        parser.error(f"missing object input(s): {missing[:5]}")
    nm = args.sdk / "bin/llvm-nm"
    defined, undefined = symbols(nm, objects)
    unresolved = undefined - defined
    report = {
        "note": "Static audit only; SDK, third-party, C++ UI and missing runtime sources are absent.",
        "runtime_sources": sources,
        "inputs": [str(p.relative_to(ROOT)) for p in objects],
        "defined_count": len(defined),
        "undefined_count": len(undefined),
        "unresolved_count": len(unresolved),
        "unresolved_platform": sorted(s for s in unresolved if s.startswith("plat_")),
        "unresolved_project": sorted(s for s in unresolved if s.startswith(("rt_", "fs_", "nvn_", "vk_"))),
        "unresolved_all": sorted(unresolved),
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2) + "\n")
    print(f"Audited {len(objects)} PS5 object/archive inputs: {len(unresolved)} unresolved symbols")
    print(f"Platform gaps: {', '.join(report['unresolved_platform'][:30]) or 'none'}")
    print(f"Project gaps: {', '.join(report['unresolved_project'][:30]) or 'none'}")
    print(f"Details: {args.out}")


if __name__ == "__main__":
    main()
