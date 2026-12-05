"""Build the currently implemented PS5 platform layer as a partial archive.

This archive is not a complete runtime or a runnable title. It contains the
portable common layer plus PS5 threads, memory, process and basic files.
"""

import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = (
    "runtime/platform/common.c",
    "runtime/platform/ps5_core.c",
    "runtime/platform/ps5_fiber.c",
    "runtime/platform/ps5_intr.c",
    "runtime/platform/ps5_metrics.c",
    "runtime/platform/ps5_libc_compat.c",
    "runtime/platform/ps5_memory.c",
    "runtime/platform/ps5_signal.c",
    "runtime/platform/ps5_process.c",
    "runtime/platform/ps5_files_read.c",
    "runtime/platform/ps5_files_write.c",
    "runtime/platform/ps5_fs_host.c",
    "runtime/platform/ps5_paths.c",
)


def build(sdk: Path, out: Path, clang: str, guest_stage: bool = False) -> Path:
    sdk = sdk.resolve()
    if not (sdk / "target/include/ps5platform/kernel.h").is_file():
        raise ValueError(f"{sdk}: prepared PS5 platform headers not found")
    ar = sdk / "bin/llvm-ar"
    if not ar.is_file():
        raise ValueError(f"{sdk}: llvm-ar not found")
    out.mkdir(parents=True, exist_ok=True)
    objects = []
    for name in SOURCES:
        source = ROOT / name
        obj = out / (source.stem + ".o")
        command = [
            clang, "-target", "x86_64-sie-ps5", "-isysroot", str(sdk),
            "-isystem", str(sdk / "target/include"), "-std=gnu11", "-O1",
            "-fPIC", "-fno-stack-protector", "-femulated-tls",
            "-fdenormal-fp-math=ieee", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "runtime"), "-c", str(source), "-o", str(obj),
        ]
        if guest_stage:
            command.append("-DASTRAL_PS5_GUEST_STAGE")
        subprocess.run(command, check=True)
        objects.append(obj)
    archive = out / "libastralchain_platform.a"
    if archive.exists():
        archive.unlink()
    subprocess.run([str(ar), "rcs", str(archive), *(str(p) for p in objects)], check=True)
    return archive


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "toolchain/ps5-sdk")
    parser.add_argument("--out", type=Path, default=ROOT / "build/ps5/platform")
    parser.add_argument("--clang", default="clang-18")
    parser.add_argument("--guest-stage", action="store_true")
    args = parser.parse_args()
    try:
        archive = build(args.sdk, args.out, args.clang, args.guest_stage)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"PS5 platform build failed: {exc}\n")
    print(f"Built {archive} from {len(SOURCES)} sources (partial platform)")


if __name__ == "__main__":
    main()
