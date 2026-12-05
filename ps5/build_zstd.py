"""Cross-compile the pinned Zstd v1.5.5 source for the PS5 target.

Fetch the official v1.5.5 tag into ignored build/ps5/deps/zstd-src first.
The source and archive remain local to this project.
"""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "toolchain/ps5-sdk"
SRC = ROOT / "build/ps5/deps/zstd-src"
OUT = ROOT / "build/ps5/deps/zstd-build"
COMMIT = "63779c798237346c2b245c546c40b72a5a5913fe"


def main() -> None:
    head = subprocess.check_output(["git", "-C", str(SRC), "rev-parse", "HEAD"], text=True).strip()
    if head != COMMIT:
        raise SystemExit(f"Expected Zstd v1.5.5 commit {COMMIT}, got {head}")
    flags = (f"-target x86_64-sie-ps5 -isysroot {SDK} "
             f"-isystem {SDK / 'target/include'} -O2 -fPIC "
             "-fno-stack-protector -femulated-tls")
    subprocess.run([
        "make", "-C", str(SRC / "lib"), "-j4", "libzstd.a",
        f"BUILD_DIR={OUT}", "CC=clang-18", f"AR={SDK / 'bin/llvm-ar'}",
        f"CFLAGS={flags}", "CPPFLAGS=-DZSTD_LEGACY_SUPPORT=0 -DZSTD_NO_ASM=1",
        "ZSTD_LEGACY_SUPPORT=0", "ZSTD_NO_ASM=1",
    ], check=True)
    print(f"PS5 Zstd: {SRC / 'lib/libzstd.a'}")


if __name__ == "__main__":
    main()
