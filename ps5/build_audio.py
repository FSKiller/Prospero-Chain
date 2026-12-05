"""Cross compile the PS5 audio adapter and Astral Chain audio services."""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "toolchain/ps5-sdk"
OUT = ROOT / "build/ps5/audio"
SOURCES = ("runtime/ps5_audio.c", "runtime/audio_mixer.c", "runtime/ov_audout.c", "runtime/ov_hwopus.c")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for name in SOURCES:
        source = ROOT / name
        obj = OUT / (source.stem + ".o")
        subprocess.run([
            "clang-18", "-target", "x86_64-sie-ps5", "-isysroot", str(SDK),
            "-isystem", str(SDK / "target/include"), "-std=gnu11", "-O1",
            "-fPIC", "-fno-stack-protector", "-femulated-tls",
            "-fdenormal-fp-math=ieee", "-Wall", "-Wextra", "-Werror",
            "-Wno-bitwise-instead-of-logical", "-Wno-unreachable-code-generic-assoc",
            "-I", str(ROOT / "runtime"),
            "-I", str(ROOT / "build/ps5/deps/opus-src/include"),
            "-c", str(source), "-o", str(obj),
        ], check=True)
        print(obj)


if __name__ == "__main__":
    main()
