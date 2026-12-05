"""Cross compile the native PS5 DualSense adapter for the full link attempt."""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "toolchain/ps5-sdk"
SOURCE = ROOT / "runtime/input_ps5.c"
OUT = ROOT / "build/ps5/input/input_ps5.o"


def main() -> None:
    OUT.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([
        "clang-18", "-target", "x86_64-sie-ps5", "-isysroot", str(SDK),
        "-isystem", str(SDK / "target/include"), "-std=gnu11", "-O1",
        "-fPIC", "-fno-stack-protector", "-femulated-tls",
        "-fdenormal-fp-math=ieee", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "runtime"), "-c", str(SOURCE), "-o", str(OUT),
    ], check=True)
    print(OUT)


if __name__ == "__main__":
    main()
