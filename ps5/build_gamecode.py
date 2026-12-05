"""Cross-compile Astral Chain's generated guest C for a PS5 homebrew title.

This builds only the game-code archive. A PS5 runtime and title linker are still
required to make an executable. Generated code stays private to its owner.
"""

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


def sources(generated: Path) -> list[Path]:
    if not (generated / "layout.h").is_file() or not (generated / "patches.h").is_file():
        raise ValueError(f"{generated}: missing layout.h or patches.h; run recomp/gen.py first")
    manifests = sorted(generated.glob("*/manifest.json"))
    if not manifests:
        raise ValueError(f"{generated}: no module manifests; run recomp/gen.py first")
    result = []
    for manifest in manifests:
        data = json.loads(manifest.read_text(encoding="utf-8"))
        if data.get("module") != manifest.parent.name:
            raise ValueError(f"{manifest}: module name does not match directory")
        names = [*data["chunks"], data["table"]]
        for name in names:
            if Path(name).name != name or not name.endswith(".c"):
                raise ValueError(f"{manifest}: unsafe or invalid source name {name!r}")
            source = manifest.parent / name
            if not source.is_file():
                raise ValueError(f"{manifest}: missing {name}")
            result.append(source)
    return result


def command_string(args: list[str]) -> str:
    return shlex.join(args)


def build(args: argparse.Namespace) -> int:
    generated = args.generated.resolve()
    files = sources(generated)
    layout = (generated / "layout.h").read_text(encoding="utf-8")
    romfs_size = re.search(r"^#define ROMFS_SIZE 0x([0-9a-fA-F]+)ull\s*$", layout, re.M)
    if not romfs_size:
        raise ValueError(f"{generated / 'layout.h'}: missing ROMFS_SIZE")
    if int(romfs_size.group(1), 16) == 0:
        if not args.dry_run:
            raise ValueError("generated layout has ROMFS_SIZE=0; merge RomFS and rerun recomp/gen.py")
        print("warning: ROMFS_SIZE=0; merge RomFS and regenerate before building", file=sys.stderr)
    sdk = args.sdk.resolve() if args.sdk else None
    if not args.dry_run:
        if sdk is None or not (sdk / "target/include").is_dir():
            raise ValueError("--sdk must name a prepared PS5 payload SDK")
        if not (sdk / "bin/llvm-ar").is_file() and not (sdk / "bin/llvm-ar.exe").is_file():
            raise ValueError(f"{sdk}: missing bin/llvm-ar")
    out = args.out.resolve()
    objects = []
    commands = []
    for source in files:
        relative = source.relative_to(generated)
        obj = out / "obj" / relative.with_suffix(".o")
        objects.append(obj)
        cmd = [args.clang, "-target", "x86_64-sie-ps5", "-fvisibility-nodllstorageclass=default"]
        if sdk:
            cmd += ["-isysroot", str(sdk), "-isystem", str(sdk / "target/include")]
        cmd += ["-std=gnu11", "-O1", "-fPIC", "-fno-stack-protector", "-fno-plt",
                "-fdenormal-fp-math=ieee",
                "-femulated-tls", "-fno-strict-aliasing", "-fvisibility=hidden",
                "-fno-omit-frame-pointer", "-march=x86-64-v3", "-Wno-return-type",
                "-Wno-unused-label", "-I", str(ROOT / "runtime"), "-I", str(generated),
                "-c", str(source), "-o", str(obj)]
        commands.append(cmd)
    if args.dry_run:
        for cmd in commands:
            print(command_string(cmd))
    else:
        for obj in objects:
            obj.parent.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            pending = {pool.submit(subprocess.run, cmd, check=True): cmd for cmd in commands}
            for done, future in enumerate(as_completed(pending), 1):
                future.result()
                if done % 10 == 0 or done == len(commands):
                    print(f"compiled {done}/{len(commands)} generated files", file=sys.stderr, flush=True)
    archive = out / "libastralchain_gamecode.a"
    ar = str(sdk / "bin/llvm-ar") if sdk else "llvm-ar"
    if os.name == "nt" and sdk and (sdk / "bin/llvm-ar.exe").is_file():
        ar += ".exe"
    if not args.dry_run and archive.exists():
        archive.unlink()
    # Batches avoid the Windows command-line length limit for large generated builds.
    for i in range(0, len(objects), 100):
        cmd = [ar, "rcs" if i == 0 else "r", str(archive),
               *(str(obj) for obj in objects[i:i + 100])]
        if args.dry_run:
            print(command_string(cmd))
        else:
            subprocess.run(cmd, check=True)
    if not args.dry_run:
        print(f"Built {archive} from {len(objects)} generated C files")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated", type=Path, default=ROOT / "generated/v101")
    parser.add_argument("--out", type=Path, default=ROOT / "build/ps5/gamecode")
    parser.add_argument("--sdk", type=Path, default=os.environ.get("PS5_PAYLOAD_SDK"))
    parser.add_argument("--clang", default=os.environ.get("PS5_CLANG", "clang-18"))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be at least 1")
    try:
        return build(args)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"PS5 game-code build: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
