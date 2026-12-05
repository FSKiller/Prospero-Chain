"""Check desktop runtime C sources against the PS5 compiler and SDK headers.

This is a compile inventory, not a linked title or a runtime validation.
"""

import argparse
import concurrent.futures
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def check(source: Path, clang: str, sdk: Path, generated: Path, objects: Path | None) -> dict:
    cmd = [
        clang, "-target", "x86_64-sie-ps5", "-isysroot", str(sdk),
        "-isystem", str(sdk / "target/include"), "-std=gnu11",
        "-DVK_NO_PROTOTYPES", "-fdenormal-fp-math=ieee", "-femulated-tls", "-fPIC",
        "-march=x86-64-v3", "-O1", "-fno-stack-protector",
        "-I", str(ROOT / "runtime"), "-I", str(generated),
        "-I", str(ROOT / "runtime/third_party/imgui"),
        "-I", str(ROOT.parent / "ps5-plume-triangle-reference/thirdparty/plume/contrib/Vulkan-Headers/include"),
        "-I", str(ROOT.parent / "ps5-plume-triangle-reference/thirdparty/plume/contrib/VulkanMemoryAllocator/include"),
        "-I", str(ROOT.parent / "ps5-plume-triangle-reference/thirdparty/plume/contrib/volk"),
    ]
    if objects is None:
        cmd.append("-fsyntax-only")
    else:
        obj = objects / source.relative_to(ROOT).with_suffix(".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        cmd += ["-c", "-o", str(obj)]
    cmd.append(str(source))
    result = subprocess.run(cmd, text=True, capture_output=True)
    return {
        "source": str(source.relative_to(ROOT)),
        "ok": result.returncode == 0,
        "diagnostic": "\n".join(result.stderr.splitlines()[:16]),
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "toolchain/ps5-sdk")
    parser.add_argument("--generated", type=Path, default=ROOT / "generated/v101")
    parser.add_argument("--clang", default="clang-18")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--objects", type=Path, help="compile each C file to PS5 objects")
    parser.add_argument("--out", type=Path, default=ROOT / "build/ps5/runtime-check.json")
    args = parser.parse_args()
    files = sorted((ROOT / "runtime").glob("*.c"))
    files += [ROOT / "runtime/platform/common.c"]
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(lambda p: check(p, args.clang, args.sdk, args.generated, args.objects), files))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(results, indent=2), encoding="utf-8")
    passed = sum(item["ok"] for item in results)
    mode = "objects" if args.objects else "syntax"
    print(f"PS5 C {mode}: {passed}/{len(results)} passed; details: {args.out}")
    for item in results:
        if not item["ok"]:
            print(f"  {item['source']}: {item['diagnostic'].splitlines()[0] if item['diagnostic'] else 'failed'}")


if __name__ == "__main__":
    main()
